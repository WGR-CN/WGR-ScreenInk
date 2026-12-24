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
#include <QTouchEvent>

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
    // 多点触控：接收原始触摸事件（QTouchEvent）。接受并处理后 Qt 不再为本触点
    // 合成鼠标事件，从根上杜绝"触控 + 合成鼠标"重复绘制；触屏触点由
    // handleTouch() 按唯一 id 独立管理，鼠标/手写笔仍走原有事件路径。
    setAttribute(Qt::WA_AcceptTouchEvents, true);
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
    // 切换工具时丢弃全部未完成的触点笔迹（触点继续按住仅维持，不再出新墨，
    // 直到抬起；新触点按新工具起笔）——与鼠标书写中途切换的既有语义一致
    abortAllTouchInk(false);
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

    // 已提交笔迹：一次缓存位图拷贝替代逐条重画（缓存失效时先全量重建）。
    // 缓存与 widget 同逻辑尺寸（DPI 缩放由 Qt 窗口渲染处理），SourceOver
    // 不会增加透明区 alpha，命中测试行为与原版一致。
    ensureInkCache();
    if (m_cacheValid && !m_inkCache.isNull()) {
        const QRect src = dirty.intersected(m_inkCache.rect());
        if (!src.isEmpty())
            p.drawImage(src, m_inkCache, src);
    }
    p.setClipRect(dirty);
    const QRectF dirtyF(dirty);

    // 以下活跃笔迹仍走原有实时绘制路径（不进缓存，无书写延迟）
    if (m_drawing && !m_current.points.isEmpty() && m_current.bounds().intersects(dirtyF))
        drawStroke(p, m_current);
    // 多点触控：所有活跃触点的未完成笔迹（各自独立，互不影响）
    for (const Stroke &s : m_touchStrokes) {
        if (s.points.isEmpty() || !s.bounds().intersects(dirtyF)) continue;
        drawStroke(p, s);
    }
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

// ---- 已提交笔迹渲染缓存（P0） ----
// 缓存只是渲染层：m_strokes/撤销栈/翻页桶/触控状态机完全不变。
// 全量重建仅在失效后第一次绘制时发生（翻页/清屏/尺寸变化为一次性成本，
// 与原版"每帧全量重画"相比不劣化）；增量提交与区域重建覆盖其余变更。

void Overlay::ensureInkCache() {
    if (m_cacheValid && m_inkCache.size() == size()) return;
    if (width() <= 0 || height() <= 0) return;
    m_inkCache = QImage(size(), QImage::Format_ARGB32_Premultiplied);
    m_inkCache.fill(Qt::transparent);
    QPainter p(&m_inkCache);
    p.setRenderHint(QPainter::Antialiasing);
    for (const Stroke &s : m_strokes) drawStroke(p, s);
    p.end();
    m_cacheValid = true;
}

void Overlay::paintCacheStroke(const Stroke &s) {
    // 缓存无效（翻页/清屏后尚未重画）时跳过：下次全量重建自然包含该笔
    if (!m_cacheValid || m_inkCache.size() != size()) return;
    QPainter p(&m_inkCache);
    p.setRenderHint(QPainter::Antialiasing);
    drawStroke(p, s);
    p.end();
}

void Overlay::rebuildCacheRegion(const QRectF &areaF) {
    if (!m_cacheValid || m_inkCache.size() != size()) return;
    // 外扩 2px 缓解抗锯齿边缘在裁剪边界上的截断差异
    QRect area = areaF.toAlignedRect().adjusted(-2, -2, 2, 2)
                     .intersected(m_inkCache.rect());
    if (area.isEmpty()) return;
    QPainter p(&m_inkCache);
    p.setRenderHint(QPainter::Antialiasing);
    // 替换式清除区域（透明），再按原始绘制顺序重绘所有与该区域相交的笔迹，
    // 保持笔画间遮挡关系与荧光笔叠加语义；区域外像素保持不变。
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(area, Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setClipRect(area);
    const QRectF clipF(area);
    for (const Stroke &s : m_strokes)
        if (s.bounds().intersects(clipF)) drawStroke(p, s);
    p.end();
}

void Overlay::resizeEvent(QResizeEvent *e) {
    // 尺寸变化：缓存重分配，下次绘制全量重建（低频事件）
    invalidateInkCache();
    QWidget::resizeEvent(e);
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
        // 混合输入保护：仍有触点橡皮未抬起时，擦除会话归属尚未结束，
        // 不能提前入撤销栈（等最后一个输入抬起时统一结算）
        if (m_touchEraseCount == 0 && !m_pendingEraseStrokes.isEmpty()) {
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
            // P0：新提交笔迹直接增画到缓存（O(1条笔)，无需全量重建）
            paintCacheStroke(m_current);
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
    QRectF affected;  // 被删笔迹的包围盒并集 = 需要重建的缓存区域
    for (int k = hits.size() - 1; k >= 0; --k) {
        affected = affected.isNull() ? m_strokes[hits[k]].bounds()
                                     : affected.united(m_strokes[hits[k]].bounds());
        m_pendingEraseStrokes.prepend(m_strokes[hits[k]]);
        m_pendingEraseIndices.prepend(hits[k]);
        m_strokes.removeAt(hits[k]);
    }
    // P0：区域重建缓存（清区后按原序重绘相交笔），屏幕只刷新该区域，
    // 替代原版的全屏 update()（500 笔场景从秒级降到毫秒级）
    if (m_cacheValid) rebuildCacheRegion(affected);
    update(affected.toAlignedRect());
}

// 返回本次操作影响的缓存区域（用于区域重建/区域刷新）。
// 空矩形 = 无需区域处理：Clear 场景已在此处整体失效缓存（全量重建）。
QRectF Overlay::applyAction(const Action &a, bool isUndo) {
    QRectF affected;
    switch (a.type) {
    case Add:
        if (isUndo) {
            if (!m_strokes.isEmpty()) {
                affected = m_strokes.last().bounds();
                m_strokes.removeLast();
            }
        } else if (!a.strokes.isEmpty()) {
            m_strokes.append(a.strokes.first());
            // P0：重做提交 → 增画到缓存，无需区域重建
            paintCacheStroke(a.strokes.first());
            affected = a.strokes.first().bounds();
        }
        break;
    case Remove:
        if (isUndo) {
            for (int k = 0; k < a.indices.size() && k < a.strokes.size(); ++k) {
                m_strokes.insert(a.indices[k], a.strokes[k]);
                affected = affected.isNull() ? a.strokes[k].bounds()
                                             : affected.united(a.strokes[k].bounds());
            }
        } else {
            for (int k = a.indices.size() - 1; k >= 0; --k) {
                affected = affected.isNull() ? m_strokes[a.indices[k]].bounds()
                                             : affected.united(m_strokes[a.indices[k]].bounds());
                m_strokes.removeAt(a.indices[k]);
            }
        }
        break;
    case Clear:
        if (isUndo) m_strokes = a.strokes;
        else m_strokes.clear();
        // 笔迹集合整体变化：缓存整体失效（惰性全量重建）
        invalidateInkCache();
        break;
    }
    return affected;
}

void Overlay::undo() {
    if (m_undo.isEmpty()) return;
    const Action a = m_undo.pop();
    const QRectF affected = applyAction(a, true);
    m_redo.push(a);
    if (!affected.isNull() && m_cacheValid) rebuildCacheRegion(affected);
    update(affected.isNull() ? QRect() : affected.toAlignedRect());
    emit changed();
}

void Overlay::redo() {
    if (m_redo.isEmpty()) return;
    const Action a = m_redo.pop();
    const QRectF affected = applyAction(a, false);
    m_undo.push(a);
    if (!affected.isNull() && m_cacheValid) rebuildCacheRegion(affected);
    update(affected.isNull() ? QRect() : affected.toAlignedRect());
    emit changed();
}

void Overlay::clear() {
    // 清屏时同时终止活跃触点（触点笔迹不属于任何页面快照，直接丢弃；
    // 否则触点继续移动会在已清空的画布上"复活"墨迹）
    abortAllTouchInk(false);
    if (m_strokes.isEmpty()) return;
    Action a;
    a.type = Clear;
    a.strokes = m_strokes;
    m_undo.push(a);
    m_redo.clear();
    beginFade(m_strokes);
    m_strokes.clear();
    invalidateInkCache();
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
    // 触点同理：全部未完成触点笔迹丢弃；残留触点按住时不再出新墨，抬起为 no-op
    abortAllTouchInk(false);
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
    invalidateInkCache();  // 翻页：整页笔迹替换，缓存整体失效（惰性全量重建）
    debugLog(QString("slideInk: page %1 -> %2 (saved %3, loaded %4)")
                 .arg(m_slideIndex).arg(idx).arg(bucket.strokes.size()).arg(next.strokes.size()));
    m_slideIndex = idx;
    update();  // 全屏重绘：旧页墨迹消失、新页墨迹重现
    emit changed();
}

void Overlay::resetInk() {
    abortAllTouchInk(false);
    m_slides.clear();
    m_slideIndex = -1;
    m_strokes.clear();
    m_fading.clear();
    m_undo.clear();
    m_redo.clear();
    m_current = Stroke();
    m_drawing = false;
    m_erasing = false;
    invalidateInkCache();
    debugLog("resetInk: all buckets cleared (slideshow start)");
    update();
    emit changed();
}

void Overlay::fadeOutAll() {
    abortAllTouchInk(false);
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
    invalidateInkCache();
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
    if (msg) {
        // 触控管线诊断：WM_POINTERDOWN/UPDATE/UP/ENTER/LEAVE(0x0246-0x024A)、
        // WM_POINTERACTIVATE(0x0245)、WM_TOUCH(0x0240)
        const UINT m = msg->message;
        if ((m >= 0x0245 && m <= 0x024B) || m == 0x0240)
            debugLog(QString("native touch msg=0x%1 wp=0x%2 lp=0x%3")
                         .arg(m, 4, 16, QChar('0'))
                         .arg(qulonglong(msg->wParam), 0, 16)
                         .arg(qulonglong(msg->lParam), 0, 16));
    }
    if (msg && msg->message == WM_HOTKEY && msg->wParam == HOTKEY_TOGGLE_ID) {
        emit toggleRequested();
        return true;
    }
    return false;
}

// ---- 多点触控 ----
// Qt 6.8 事件机制：Windows 触点经 WM_POINTER 进入 Qt 指针处理栈，以 QTouchEvent
// （QPointerEvent 子类）送达开启 WA_AcceptTouchEvents 的 widget。一次事件携带
// 全部触点（QEventPoint），以 id 唯一区分、state 标记按下/更新/释放。
// 在此 return true 接受后，Qt 不再为这些触点合成鼠标事件——触控与鼠标
// 两条路径彻底解耦，不会重复绘制。手写笔走 QTabletEvent/鼠标路径，不受影响。

bool Overlay::event(QEvent *e) {
    switch (e->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        if (m_tool == Tool::Cursor) break;  // 鼠标模式窗口本身穿透，走既有合成路径兜底
        debugLog(QString("event() touch type=%1 tool=%2").arg(int(e->type())).arg(int(m_tool)));
        handleTouch(static_cast<QTouchEvent *>(e));
        return true;
    case QEvent::TouchCancel:
        // 系统级取消（窗口失焦/ palm rejection 等）：终止全部触点会话，不残留未完成笔迹；
        // 已发生的擦除仍记入撤销栈，保证可回退
        if (m_tool == Tool::Cursor) break;
        abortAllTouchInk(true);
        return true;
    default:
        break;
    }
    return QWidget::event(e);
}

bool Overlay::handleTouch(QTouchEvent *te) {
    debugLog(QString("touch ev=%1 points=%2")
                 .arg(int(te->type())).arg(te->pointCount()));
    for (const QEventPoint &pt : te->points()) {
        const qint64 id = pt.id();
        const QPointF pos = pt.position();
        const auto st = pt.state();
        if (st & QEventPoint::Pressed) {
            if (m_tool == Tool::Pen || m_tool == Tool::Highlighter) {
                Stroke s;
                s.kind = (m_tool == Tool::Highlighter) ? Stroke::Highlighter : Stroke::Pen;
                s.color = m_color;
                s.width = (m_tool == Tool::Highlighter) ? m_hlWidth : m_width;
                s.appendPoint(pos);
                m_touchStrokes.insert(id, s);
                m_redo.clear();
                update(s.bounds().toAlignedRect());
                emit changed();
            } else if (m_tool == Tool::Eraser) {
                // 多指橡皮：每个触点独立擦除，共用一个撤销会话（最后一个输入抬起时结算）
                ++m_touchEraseCount;
                m_touchErasePos.insert(id, pos);
                eraseAt(pos);
            }
        } else if (st & QEventPoint::Updated) {
            auto it = m_touchStrokes.find(id);
            if (it != m_touchStrokes.end()) {
                // 书写路径：与鼠标一致的最小线段密度与局部脏矩形刷新
                Stroke &s = *it;
                const QPointF last = s.points.last();
                if (QLineF(pos, last).length() < 1.5) continue;
                s.appendPoint(pos);
                const qreal m = s.width / 2 + 6;
                QRectF dirty(last, pos);
                dirty = dirty.normalized().adjusted(-m, -m, m, m);
                update(dirty.toAlignedRect());
            } else {
                auto pit = m_touchErasePos.find(id);
                if (pit != m_touchErasePos.end() && QLineF(pos, *pit).length() >= 3.0) {
                    *pit = pos;
                    eraseAt(pos);
                }
            }
        } else if (st & QEventPoint::Released) {
            auto it = m_touchStrokes.find(id);
            if (it != m_touchStrokes.end()) {
                // 触点抬起：本触点笔迹独立入栈；其他触点不受影响，继续书写
                const Stroke s = *it;
                m_touchStrokes.erase(it);
                if (!s.points.isEmpty()) {
                    update(s.bounds().toAlignedRect());
                    Action a;
                    a.type = Add;
                    a.strokes << s;
                    m_strokes << s;
                    m_undo.push(a);
                    // 多触点同时释放：各自独立结算（逐笔入撤销栈），一次撤销回退一笔，
                    // 与单笔书写行为完全一致；结算顺序按事件内触点顺序，结果确定
                    // P0：新提交笔迹直接增画到缓存
                    paintCacheStroke(s);
                }
                emit changed();
            } else if (m_touchErasePos.contains(id)) {
                m_touchErasePos.remove(id);
                if (m_touchEraseCount > 0) --m_touchEraseCount;
                if (m_touchEraseCount == 0 && !m_erasing && !m_pendingEraseStrokes.isEmpty()) {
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
            }
            // 未知 id 的释放（翻页/清屏/切工具后的残留触点）：no-op，绝不误终止其他触点
        }
        // Stationary 触点：无位移，跳过
    }
    return true;
}

void Overlay::abortAllTouchInk(bool recordEraseUndo) {
    if (m_touchStrokes.isEmpty() && m_touchEraseCount == 0) return;
    // 清除未完成笔迹的显示残留
    for (const Stroke &s : m_touchStrokes)
        if (!s.points.isEmpty()) update(s.bounds().toAlignedRect());
    m_touchStrokes.clear();
    m_touchErasePos.clear();
    const bool hadErase = m_touchEraseCount > 0 && !m_pendingEraseStrokes.isEmpty();
    m_touchEraseCount = 0;
    if (hadErase) {
        if (recordEraseUndo) {
            // 已物理移除的墨迹记入撤销栈，撤销可恢复
            Action a;
            a.type = Remove;
            a.strokes = m_pendingEraseStrokes;
            a.indices = m_pendingEraseIndices;
            m_undo.push(a);
            m_redo.clear();
            m_pendingEraseStrokes.clear();
            m_pendingEraseIndices.clear();
            emit changed();
        } else {
            // 翻页/清屏/切工具：与既有鼠标行为一致，直接丢弃擦除会话
            m_pendingEraseStrokes.clear();
            m_pendingEraseIndices.clear();
        }
    }
}
