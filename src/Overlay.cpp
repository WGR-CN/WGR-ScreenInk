// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "Overlay.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QCursor>
#include <QPropertyAnimation>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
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
        // 用描边轮廓一次性填充：同一笔重叠处不会加深。
        // P2：轮廓由 Stroke::outline() 缓存（stroker 只算一次，提交/重建/
        // 区域重绘/淡出动画全部复用），颜色与透明度仍在填充时设置。
        QColor c = s.color;
        c.setAlpha(96);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(s.outline());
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
    m_bmpRoundStart = m_bmpClock;   // 淘汰只针对跨轮冷位图（thrashing 保护）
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
    const QRect areaRect(area);
    // P4：相交笔优先用已光栅化的单笔位图合成（惰性建立、LRU 预算管理），
    // 位图缺失（首次/被淘汰/预算耗尽）时回退矢量绘制——两条路径输出
    // 逐像素一致（位图合成与矢量绘制在同一 raster 管线下数学等价）。
    // 位图合成用"可见子矩形"绘制而非整张+clip：Qt raster 对带 clip 的
    // drawImage 走 generic 逐像素路径，大位图小 clip 时远慢于矢量；
    // 子矩形裁剪后目标矩形天然落在区域内，无 clip 的 raster fast path，
    // 且可见像素集合与 clip 版完全相同（输出逐像素一致）。
    for (int i = 0; i < m_strokes.size(); ++i) {
        const Stroke &s = m_strokes[i];
        if (!s.bounds().intersects(clipF)) continue;
        if (ensureStrokeBitmap(i)) {
            const StrokeBitmap &b = m_bmpPool[i];
            const QRect bm(b.pos, b.img.size());
            const QRect vis = bm.intersected(areaRect);
            if (!vis.isEmpty()) {
                // 临时关闭 clip：位图子矩形已完全落在区域内，
                // 无 clip 的 drawImage 走 raster fast path（SIMD blend）
                p.setClipping(false);
                p.drawImage(vis.topLeft(), b.img,
                            QRect(vis.topLeft() - bm.topLeft(), vis.size()));
                p.setClipRect(areaRect);
            }
        } else {
            drawStroke(p, s);
        }
    }
    p.end();
}

// ---- 单笔迹位图缓存（P4） ----

bool Overlay::ensureStrokeBitmap(int i) {
    if (m_bmpBudget <= 0) return false;   // 预算 0 = 禁用位图层（纯矢量兜底）
    if (i < 0 || i >= m_bmpPool.size()) return false;
    if (m_bmpPool[i].valid) {
        m_bmpStamp[i] = ++m_bmpClock;   // LRU touch
        return true;
    }
    const Stroke &s = m_strokes[i];
    if (s.points.isEmpty()) return false;
    // 位图边界 = 笔迹包围盒（已含 width/2+2 margin）外扩 2px，
    // 覆盖完整抗锯齿外沿，合成时无边缘截断
    const QRect r = s.bounds().toAlignedRect().adjusted(-2, -2, 2, 2)
                        .intersected(QRect(0, 0, width(), height()));
    if (r.isEmpty()) return false;
    // 预算预检（光栅化之前，避免白做矢量光栅化）：
    // 1) 单笔位图超过预算的笔永远放不下，直接矢量兜底；
    // 2) 池满时统计"跨轮冷位图"（本轮未 touch 的）可腾出的字节，
    //    腾不出（working set 超预算的滚动场景）也直接矢量兜底——
    //    消除建/淘汰/重建 thrashing，热重建退化为"位图命中 + 矢量兜底"，
    //    性能不劣于纯矢量路径
    const qlonglong estBytes = qlonglong(r.width()) * r.height() * 4;
    if (estBytes > m_bmpBudget) return false;
    if (m_bmpBytes + estBytes > m_bmpBudget) {
        qlonglong coldBytes = 0;
        for (int k = 0; k < m_bmpPool.size(); ++k) {
            if (k == i || !m_bmpPool[k].valid) continue;
            if (m_bmpStamp[k] < m_bmpRoundStart)
                coldBytes += m_bmpPool[k].img.sizeInBytes();
        }
        if (m_bmpBytes - coldBytes + estBytes > m_bmpBudget) return false;
    }
    QImage img(r.size(), QImage::Format_ARGB32_Premultiplied);
    if (img.isNull()) return false;
    img.fill(Qt::transparent);
    QPainter q(&img);
    q.setRenderHint(QPainter::Antialiasing);
    q.translate(-r.topLeft());
    drawStroke(q, s);
    q.end();
    const qlonglong bytes = img.sizeInBytes();
    // 预算检查：超限时仅淘汰"跨轮冷位图"（本轮尚未 touch 的）腾位；
    // 无跨轮冷位图可淘汰（池满且内容都是本轮/近轮热数据 = working set
    // 超预算的滚动场景）时放弃建位图、回退矢量兜底，绝不超限直建。
    // 这保证字节统计恒 ≤ 预算，且热重建退化为"位图命中部分 + 矢量兜底
    // 其余"，性能不劣于纯矢量路径（消除建/淘汰/重建的 thrashing 开销）。
    if (m_bmpBytes + bytes > m_bmpBudget) {
        while (m_bmpBytes + bytes > m_bmpBudget) {
            int oldest = -1;
            for (int k = 0; k < m_bmpPool.size(); ++k) {
                if (k == i || !m_bmpPool[k].valid) continue;
                // 只淘汰跨轮冷位图：本轮已 touch 的（stamp ≥ roundStart）不淘汰
                if (m_bmpStamp[k] < m_bmpRoundStart
                    && (oldest < 0 || m_bmpStamp[k] < m_bmpStamp[oldest]))
                    oldest = k;
            }
            if (oldest < 0) return false;   // 池满且全为热数据：矢量兜底
            dropStrokeBitmap(oldest);
        }
    }
    m_bmpPool[i].img = img;
    m_bmpPool[i].pos = r.topLeft();
    m_bmpPool[i].valid = true;
    m_bmpBytes += bytes;
    m_bmpStamp[i] = ++m_bmpClock;
    return true;
}

void Overlay::dropStrokeBitmap(int i) {
    if (i < 0 || i >= m_bmpPool.size()) return;
    if (m_bmpPool[i].valid) {
        m_bmpBytes -= m_bmpPool[i].img.sizeInBytes();
        m_bmpPool[i] = StrokeBitmap{};
        m_bmpStamp[i] = 0;
    }
}

void Overlay::bmpPoolAppend() {
    m_bmpPool.append(StrokeBitmap{});
    m_bmpStamp.append(0);
}

void Overlay::bmpPoolRemoveAt(int idx) {
    dropStrokeBitmap(idx);
    m_bmpPool.removeAt(idx);
    m_bmpStamp.removeAt(idx);
}

void Overlay::bmpPoolInsertAt(int idx) {
    m_bmpPool.insert(idx, StrokeBitmap{});
    m_bmpStamp.insert(idx, 0);
}

void Overlay::bmpPoolReset(int n) {
    // 全部释放（字节统计归零）后重建 n 个 invalid 占位
    m_bmpPool.clear();
    m_bmpStamp.clear();
    m_bmpBytes = 0;
    m_bmpPool.resize(n);
    m_bmpStamp.resize(n);
    for (int i = 0; i < n; ++i) {
        m_bmpPool[i] = StrokeBitmap{};
        m_bmpStamp[i] = 0;
    }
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
        m_current.width = (m_tool == Tool::Highlighter) ? highlighterWidth() : m_width;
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
            // P4：位图池同步追加 invalid 占位（惰性，不立即分配）
            bmpPoolAppend();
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
        // P4：先释放该笔位图（字节回收）再同步移除条目，保持与 m_strokes 平行
        bmpPoolRemoveAt(hits[k]);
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
                bmpPoolRemoveAt(m_strokes.size() - 1);  // P4：先释放位图再移除
                m_strokes.removeLast();
            }
        } else if (!a.strokes.isEmpty()) {
            m_strokes.append(a.strokes.first());
            // P0：重做提交 → 增画到缓存，无需区域重建
            paintCacheStroke(a.strokes.first());
            bmpPoolAppend();  // P4：位图池同步占位
            affected = a.strokes.first().bounds();
        }
        break;
    case Remove:
        if (isUndo) {
            for (int k = 0; k < a.indices.size() && k < a.strokes.size(); ++k) {
                m_strokes.insert(a.indices[k], a.strokes[k]);
                bmpPoolInsertAt(a.indices[k]);  // P4：原索引占位（惰性重建）
                affected = affected.isNull() ? a.strokes[k].bounds()
                                             : affected.united(a.strokes[k].bounds());
            }
        } else {
            for (int k = a.indices.size() - 1; k >= 0; --k) {
                affected = affected.isNull() ? m_strokes[a.indices[k]].bounds()
                                             : affected.united(m_strokes[a.indices[k]].bounds());
                bmpPoolRemoveAt(a.indices[k]);  // P4：先释放位图再同步移除
                m_strokes.removeAt(a.indices[k]);
            }
        }
        break;
    case Clear:
        if (isUndo) m_strokes = a.strokes;
        else m_strokes.clear();
        // 笔迹集合整体变化：缓存整体失效（惰性全量重建）
        invalidateInkCache();
        // P4：位图池整体重置（旧位图全部回收，按新笔数重建占位）
        bmpPoolReset(m_strokes.size());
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
    bmpPoolReset(0);  // P4：清屏释放全部单笔位图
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
    // P4：翻页释放全部单笔位图（含旧页），新页按笔数重建 invalid 占位；
    // 返回本页时首次区域重建将按需重建位图（冷），后续命中（热）
    bmpPoolReset(m_strokes.size());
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
    bmpPoolReset(0);  // P4：重置释放全部单笔位图
    m_fading.clear();
    m_fadingBounds = QRectF();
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
        bmpPoolReset(0);  // P4：淡出清屏释放全部单笔位图
    }
    invalidateInkCache();
    update();
    emit changed();
}

void Overlay::beginFade(const QList<Stroke> &ink) {
    if (ink.isEmpty()) return;
    m_fading = ink;   // 旧墨迹先保留用于淡出动画
    // 低端设备优化：淡出动画 280ms 逐帧重绘只覆盖旧墨迹总包围盒（含笔宽 + AA 余量），
    // 不再每帧全屏 update()（全屏透明窗口整屏重绘在低端机上是明显卡顿尖峰）
    QRectF fb;
    for (const Stroke &s : ink) {
        const QRectF b = s.bounds();
        fb = fb.isNull() ? b : fb.united(b);
    }
    m_fadingBounds = fb;
    // 过渡动画：墨迹在 280ms 内柔和淡出
    m_inkOpacity = 1.0;
    auto *anim = new QPropertyAnimation(this, "inkOpacity", this);
    anim->setDuration(280);
    anim->setStartValue(1.0);
    anim->setEndValue(0.0);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim, &QPropertyAnimation::finished, this, [this] {
        const QRect clearRect = m_fadingBounds.toAlignedRect().adjusted(-2, -2, 2, 2);
        m_fading.clear();
        m_fadingBounds = QRectF();
        m_inkOpacity = 1.0;
        if (!clearRect.isEmpty()) update(clearRect); else update();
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
                s.width = (m_tool == Tool::Highlighter) ? highlighterWidth() : m_width;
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
                    // P4：位图池同步追加 invalid 占位（惰性）
                    bmpPoolAppend();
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
