// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "Overlay.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QCursor>
#include <QPropertyAnimation>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QScreen>

#include <windows.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTextStream>

static const int HOTKEY_TOGGLE_ID = 1;

// 调试日志：仅当设置环境变量 WGR_DEBUG，或 exe 目录下存在名为 WGR_DEBUG 的文件时，
// 写入 exe 目录下 wgr-debug.log（默认关闭，不影响正常使用）
static void debugLog(const QString &msg) {
    static const bool enabled = qEnvironmentVariableIsSet("WGR_DEBUG")
                                || QFile::exists(QDir(QCoreApplication::applicationDirPath()).filePath("WGR_DEBUG"));
    if (!enabled) return;
    QFile f(QDir(QCoreApplication::applicationDirPath()).filePath("wgr-debug.log"));
    if (!f.open(QIODevice::Append | QIODevice::Text)) return;
    QTextStream(&f) << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << "  " << msg << "\n";
}

Overlay::Overlay(QWidget *parent) : QWidget(parent) {
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                   | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::StrongFocus);
    // 不开鼠标追踪：书写/擦除均在按住时产生 move，无按键的移动事件全部省略（低端机减负）
    setMinimumSize(1, 1);

    // 覆盖整个虚拟桌面（支持多屏）
    if (QScreen *primary = QGuiApplication::primaryScreen())
        setGeometry(primary->virtualGeometry());

    // 全局热键：Ctrl+Alt+D 切换批注/鼠标模式
    HWND hwnd = reinterpret_cast<HWND>(winId());
    RegisterHotKey(hwnd, HOTKEY_TOGGLE_ID, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'D');
}

Overlay::~Overlay() {
    HWND hwnd = reinterpret_cast<HWND>(winId());
    UnregisterHotKey(hwnd, HOTKEY_TOGGLE_ID);
}

void Overlay::setTool(Tool t) {
    m_tool = t;
    m_drawing = false;
    m_erasing = false;
    m_current = Stroke();
    setInputPassthrough(t == Tool::Cursor);
    {
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        debugLog(QString("setTool(%1) exstyle=0x%2 TRANSPARENT=%3 geometry=%4x%5")
                     .arg(int(t), 0, 10).arg(qulonglong(ex), 0, 16)
                     .arg((ex & WS_EX_TRANSPARENT) ? 1 : 0)
                     .arg(width()).arg(height()));
    }
    switch (t) {
    case Tool::Pen:
    case Tool::Highlighter:
        // 自定义小圆点光标：低调、跟随笔色（替代十字光标）
        updateCursor();
        break;
    case Tool::Eraser:
        setCursor(Qt::PointingHandCursor);
        break;
    default:
        setCursor(Qt::ArrowCursor);
        break;
    }
    update();
    emit changed();
}

void Overlay::setInputPassthrough(bool on) {
    HWND hwnd = reinterpret_cast<HWND>(winId());
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const LONG_PTR neu = on ? (ex | WS_EX_TRANSPARENT) : (ex & ~WS_EX_TRANSPARENT);
    if (neu != ex) {
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, neu);
        // 扩展样式的变更必须触发一次框架重算，否则对鼠标命中测试可能不生效；
        // SWP_NOZORDER 必须带上：不带时 z 序参数为 nullptr 会让窗口跳到所在 TOPMOST 组顶端，
        // 盖住工具栏/翻页条，导致画笔模式下点翻页条、工具栏无响应
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

void Overlay::updateCursor() {
    // 16x16 小圆点：白色描边保证在深浅内容上都可见，内部填充当前笔色
    QPixmap pm(16, 16);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(255, 255, 255, 230), 2));
        p.setBrush(m_color);
        p.drawEllipse(4, 4, 8, 8);
    }
    setCursor(QCursor(pm, 8, 8));
}

void Overlay::drawStroke(QPainter &p, const Stroke &s) const {
    if (s.points.isEmpty()) return;
    const QPainterPath path = s.path();
    if (s.kind == Stroke::Highlighter) {
        // 用描边轮廓一次性填充：同一笔重叠处不会加深
        QPainterPathStroker stroker;
        stroker.setWidth(s.width);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        QColor c = s.color;
        c.setAlpha(96);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(stroker.createStroke(path));
    } else {
        p.setPen(QPen(s.color, s.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

void Overlay::paintEvent(QPaintEvent *e) {
    QPainter p(this);
    // 只重画本次事件涉及的区域（脏矩形）；alpha=1 底色保证该区域仍可命中鼠标
    const QRect dirty = e->rect();
    p.fillRect(dirty, QColor(0, 0, 0, 1));
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipRect(dirty);
    const QRectF dirtyF(dirty);
    // 包围盒与脏矩形不相交的笔画直接跳过
    for (const Stroke &s : m_strokes) {
        if (!s.bounds().intersects(dirtyF)) continue;
        drawStroke(p, s);
    }
    if (m_drawing && !m_current.points.isEmpty() && m_current.bounds().intersects(dirtyF))
        drawStroke(p, m_current);
    if (!m_fading.isEmpty()) {
        // 清屏过渡：旧墨迹按动画透明度淡出
        p.setOpacity(qBound(0.0, m_inkOpacity, 1.0));
        for (const Stroke &s : m_fading) {
            if (!s.bounds().intersects(dirtyF)) continue;
            drawStroke(p, s);
        }
        p.setOpacity(1.0);
    }
}

void Overlay::mousePressEvent(QMouseEvent *e) {
    debugLog(QString("mousePress button=%1 pos=%2,%3 tool=%4")
                 .arg(int(e->button())).arg(e->position().x(), 0, 'f', 0).arg(e->position().y(), 0, 'f', 0).arg(int(m_tool)));
    if (e->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(e);
        return;
    }
    const QPointF pos = e->position();
    if (m_tool == Tool::Eraser) {
        m_erasing = true;
        m_lastErasePos = pos;
        m_pendingEraseStrokes.clear();
        m_pendingEraseIndices.clear();
        eraseAt(pos);
        return;
    }
    if (m_tool == Tool::Pen || m_tool == Tool::Highlighter) {
        m_drawing = true;
        m_current = Stroke();
        m_current.kind = (m_tool == Tool::Highlighter) ? Stroke::Highlighter : Stroke::Pen;
        m_current.color = m_color;
        m_current.width = (m_tool == Tool::Highlighter) ? m_hlWidth : m_width;
        m_current.appendPoint(pos);
        m_redo.clear();
        update(m_current.bounds().toAlignedRect());
        emit changed();
    }
}

void Overlay::mouseMoveEvent(QMouseEvent *e) {
    const QPointF pos = e->position();
    if (m_erasing) {
        if (QLineF(pos, m_lastErasePos).length() >= 3.0) {
            m_lastErasePos = pos;
            eraseAt(pos);
        }
        return;
    }
    if (m_drawing) {
        const QPointF last = m_current.points.last();
        if (QLineF(pos, last).length() < 1.5) return;
        m_current.appendPoint(pos);
        // 局部刷新：只重画新增线段附近区域（低端机流畅书写的关键路径）
        const qreal m = m_current.width / 2 + 6;
        QRectF dirty(last, pos);
        dirty = dirty.normalized().adjusted(-m, -m, m, m);
        update(dirty.toAlignedRect());
    }
}

void Overlay::mouseReleaseEvent(QMouseEvent *e) {
    if (m_erasing && e->button() == Qt::LeftButton) {
        m_erasing = false;
        if (!m_pendingEraseStrokes.isEmpty()) {
            Action a;
            a.type = Remove;
            a.strokes = m_pendingEraseStrokes;
            a.indices = m_pendingEraseIndices;
            m_undo.push(a);
            m_redo.clear();
            m_pendingEraseStrokes.clear();
            m_pendingEraseIndices.clear();
            emit changed();
        }
        return;
    }
    if (m_drawing && e->button() == Qt::LeftButton) {
        m_drawing = false;
        if (!m_current.points.isEmpty()) {
            update(m_current.bounds().toAlignedRect());
            Action a;
            a.type = Add;
            a.strokes << m_current;
            m_strokes << m_current;
            m_undo.push(a);
        }
        m_current = Stroke();
        emit changed();
    }
}

void Overlay::eraseAt(const QPointF &pos) {
    QList<int> hits;
    for (int i = 0; i < m_strokes.size(); ++i)
        if (m_strokes[i].hit(pos, m_eraserRadius)) hits << i;
    if (hits.isEmpty()) return;
    // 从后往前删除，保证前面的索引仍然有效；索引按升序记录以便撤销时原位恢复
    for (int k = hits.size() - 1; k >= 0; --k) {
        m_pendingEraseStrokes.prepend(m_strokes[hits[k]]);
        m_pendingEraseIndices.prepend(hits[k]);
        m_strokes.removeAt(hits[k]);
    }
    update();
}

void Overlay::applyAction(const Action &a, bool isUndo) {
    switch (a.type) {
    case Add:
        if (isUndo) {
            if (!m_strokes.isEmpty()) m_strokes.removeLast();
        } else if (!a.strokes.isEmpty()) {
            m_strokes.append(a.strokes.first());
        }
        break;
    case Remove:
        if (isUndo) {
            for (int k = 0; k < a.indices.size() && k < a.strokes.size(); ++k)
                m_strokes.insert(a.indices[k], a.strokes[k]);
        } else {
            for (int k = a.indices.size() - 1; k >= 0; --k) m_strokes.removeAt(a.indices[k]);
        }
        break;
    case Clear:
        if (isUndo) m_strokes = a.strokes;
        else m_strokes.clear();
        break;
    }
}

void Overlay::undo() {
    if (m_undo.isEmpty()) return;
    const Action a = m_undo.pop();
    applyAction(a, true);
    m_redo.push(a);
    update();
    emit changed();
}

void Overlay::redo() {
    if (m_redo.isEmpty()) return;
    const Action a = m_redo.pop();
    applyAction(a, false);
    m_undo.push(a);
    update();
    emit changed();
}

void Overlay::clear() {
    if (m_strokes.isEmpty()) return;
    Action a;
    a.type = Clear;
    a.strokes = m_strokes;
    m_undo.push(a);
    m_redo.clear();
    beginFade(m_strokes);
    m_strokes.clear();
    update();
    emit changed();
}

void Overlay::setSlideIndex(int idx) {
    if (idx == m_slideIndex) return;
    // 正在书写时翻页：丢弃未完成的当前笔迹（它属于旧页面，无法可靠归属）
    if (m_drawing || m_erasing) {
        m_drawing = false;
        m_erasing = false;
        m_current = Stroke();
        m_pendingEraseStrokes.clear();
        m_pendingEraseIndices.clear();
    }
    // 当前页墨迹与撤销栈存入桶，再取出目标页的
    SlideInk bucket;
    bucket.strokes = m_strokes;
    bucket.undo = m_undo;
    bucket.redo = m_redo;
    m_slides.insert(m_slideIndex, bucket);
    const SlideInk next = m_slides.value(idx);
    m_strokes = next.strokes;
    m_undo = next.undo;
    m_redo = next.redo;
    debugLog(QString("slideInk: page %1 -> %2 (saved %3, loaded %4)")
                 .arg(m_slideIndex).arg(idx).arg(bucket.strokes.size()).arg(next.strokes.size()));
    m_slideIndex = idx;
    update();  // 全屏重绘：旧页墨迹消失、新页墨迹重现
    emit changed();
}

void Overlay::resetInk() {
    m_slides.clear();
    m_slideIndex = -1;
    m_strokes.clear();
    m_fading.clear();
    m_undo.clear();
    m_redo.clear();
    m_current = Stroke();
    m_drawing = false;
    m_erasing = false;
    debugLog("resetInk: all buckets cleared (slideshow start)");
    update();
    emit changed();
}

void Overlay::fadeOutAll() {
    m_slides.clear();
    m_slideIndex = -1;
    m_undo.clear();
    m_redo.clear();
    m_drawing = false;
    m_erasing = false;
    m_current = Stroke();
    debugLog("fadeOutAll: slideshow end, fading all ink");
    if (!m_strokes.isEmpty()) {
        beginFade(m_strokes);
        m_strokes.clear();
    }
    update();
    emit changed();
}

void Overlay::beginFade(const QList<Stroke> &ink) {
    if (ink.isEmpty()) return;
    m_fading = ink;   // 旧墨迹先保留用于淡出动画
    // 过渡动画：墨迹在 280ms 内柔和淡出
    m_inkOpacity = 1.0;
    auto *anim = new QPropertyAnimation(this, "inkOpacity", this);
    anim->setDuration(280);
    anim->setStartValue(1.0);
    anim->setEndValue(0.0);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim, &QPropertyAnimation::finished, this, [this] {
        m_fading.clear();
        m_inkOpacity = 1.0;
        update();
    });
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void Overlay::keyPressEvent(QKeyEvent *e) {
    if (e->matches(QKeySequence::Undo)) { undo(); return; }
    if (e->matches(QKeySequence::Redo)
        || (e->modifiers() == (Qt::ControlModifier | Qt::ShiftModifier) && e->key() == Qt::Key_Z)) {
        redo();
        return;
    }
    if (e->key() == Qt::Key_Escape) {
        emit toolRequested(Tool::Cursor);
        return;
    }
    // 放映翻页：翻页笔与键盘的 PgDn、→、空格 = 下一页；PgUp、← = 上一页
    switch (e->key()) {
    case Qt::Key_PageDown:
    case Qt::Key_Right:
    case Qt::Key_Space:
        emit pageFlipRequested(1);
        return;
    case Qt::Key_PageUp:
    case Qt::Key_Left:
        emit pageFlipRequested(-1);
        return;
    default:
        break;
    }
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) {
        clear();
        return;
    }
    QWidget::keyPressEvent(e);
}

bool Overlay::nativeEvent(const QByteArray &type, void *message, qintptr *result) {
    Q_UNUSED(type)
    Q_UNUSED(result)
    MSG *msg = static_cast<MSG *>(message);
    if (msg && msg->message == WM_HOTKEY && msg->wParam == HOTKEY_TOGGLE_ID) {
        emit toggleRequested();
        return true;
    }
    return false;
}
