#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR
#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QStack>
#include <QWidget>
#include "Common.h"

class QTouchEvent;

// 全屏透明置顶批注层
class Overlay : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal inkOpacity READ inkOpacity WRITE setInkOpacity)
public:
    explicit Overlay(QWidget *parent = nullptr);
    ~Overlay() override;

    // 清屏时旧墨迹的淡出透明度（供属性动画驱动）
    // 低端设备优化：淡出逐帧只重绘旧墨迹包围盒区域，不再全屏 update()
    qreal inkOpacity() const { return m_inkOpacity; }
    void setInkOpacity(qreal v) {
        m_inkOpacity = v;
        if (!m_fadingBounds.isEmpty())
            update(m_fadingBounds.toAlignedRect().adjusted(-2, -2, 2, 2));
        else
            update();
    }

    void setTool(Tool t);
    Tool tool() const { return m_tool; }
    bool isAnnotating() const { return m_tool != Tool::Cursor; }

    QColor color() const { return m_color; }
    void setColor(const QColor &c) {
        m_color = c;
        if (m_tool == Tool::Pen || m_tool == Tool::Highlighter) updateCursor();
    }
    qreal penWidth() const { return m_width; }
    void setPenWidth(qreal w) { m_width = qBound(1.0, w, 60.0); }

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    int strokeCount() const { return m_strokes.size(); }

public slots:
    void undo();
    void redo();
    void clear();

    // 放映按页墨迹：切换当前页（旧页墨迹入库，载入新页墨迹）
    void setSlideIndex(int idx);
    // 放映开始：清空全部墨迹与按页桶（新一轮放映从白板开始）
    void resetInk();
    // 放映结束：全部墨迹淡出清空
    void fadeOutAll();

signals:
    void changed();              // 笔画栈或工具状态变化（刷新撤销/重做按钮）
    void toolRequested(Tool t);  // Esc 请求切回鼠标模式
    void toggleRequested();      // 全局热键 Ctrl+Alt+D
    void pageFlipRequested(int delta);  // 放映翻页：+1 下一页 / -1 上一页

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool event(QEvent *e) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;

private:
    enum ActionType { Add, Remove, Clear };
    struct Action {
        int type = Add;
        QList<Stroke> strokes;
        QList<int> indices;
    };
    // 一页的墨迹快照：笔迹 + 独立撤销/重做栈
    struct SlideInk {
        QList<Stroke> strokes;
        QStack<Action> undo;
        QStack<Action> redo;
    };

    // 执行撤销/重做动作；返回受影响的缓存区域（空矩形 = Clear 场景，
    // 该场景下缓存已整体失效，无需区域重建）
    QRectF applyAction(const Action &a, bool isUndo);
    void setInputPassthrough(bool on);
    void drawStroke(QPainter &p, const Stroke &s) const;
    void eraseAt(const QPointF &pos);
    void updateCursor();
    void beginFade(const QList<Stroke> &ink);  // 旧墨迹淡出动画共用入口

    // ---- 已提交笔迹渲染缓存（P0，仅渲染层，不改变数据模型） ----
    // m_inkCache 保存全部已提交笔迹的光栅化结果；paintEvent 用一次
    // drawImage 替代"逐条重画全部历史笔迹"。缓存失效时惰性全量重建。
    void ensureInkCache();                       // 惰性分配 + 全量重建
    void paintCacheStroke(const Stroke &s);      // 提交新笔：只画该笔到缓存
    void rebuildCacheRegion(const QRectF &area); // 区域重建：清区后按原序重绘相交笔
    void invalidateInkCache() { m_cacheValid = false; }

    // ---- 单笔迹独立位图缓存（P4，惰性 + LRU 预算，可丢弃渲染层） ----
    // 区域重建时把"相交笔矢量重绘"替换为"已光栅化位图合成"。
    // 惰性：提交/重做仍走矢量路径，不立即分配；首次区域重建需要某笔时
    // 才建位图；预算（默认 64MB）超限时 LRU 淘汰最冷位图；位图缺失时
    // 回退矢量绘制。位图随 m_strokes 生命周期同步（增删/翻页/清屏回收）。
    struct StrokeBitmap {
        QImage img;    // ARGB32_Premultiplied，位图自身坐标（含 AA 外沿余量）
        QPoint pos;    // 位图左上角在逻辑坐标中的位置
        bool valid = false;
    };
    bool ensureStrokeBitmap(int i);  // 惰性建/复用位图；false = 走矢量兜底
    void dropStrokeBitmap(int i);    // 释放单笔位图并回收字节统计
    void bmpPoolAppend();            // 提交笔迹同步：追加 invalid 占位
    void bmpPoolRemoveAt(int idx);   // 笔迹删除同步：释放 + 移除条目
    void bmpPoolInsertAt(int idx);   // 撤销恢复同步：按原索引插入占位
    void bmpPoolReset(int n);        // 翻页/清屏/重置同步：全清 + n 个占位

    QVector<StrokeBitmap> m_bmpPool;   // 与 m_strokes 一一对应（可部分 invalid）
    QVector<qint64> m_bmpStamp;        // LRU 使用戳（与 m_bmpPool 平行）
    qlonglong m_bmpBytes = 0;          // 实际分配字节（与缓存生命周期严格对应）
    qlonglong m_bmpBudget = 64LL * 1024 * 1024;  // 位图预算（默认 64MB）
    qint64 m_bmpClock = 0;             // 单调使用时钟
    qint64 m_bmpRoundStart = 0;        // 本轮区域重建开始时的时钟（淘汰只针对跨轮冷位图）

    // ---- 多点触控（按触点唯一 ID 管理独立输入状态） ----
    bool handleTouch(QTouchEvent *te);
    // 终止全部活跃触点会话（翻页/清屏/切工具：丢弃未完成笔迹；
    // recordEraseUndo=true 时把已发生的擦除记入撤销栈，保证可回退）
    void abortAllTouchInk(bool recordEraseUndo);

    Tool m_tool = Tool::Cursor;
    QColor m_color = QColor("#FF3B30");
    qreal m_width = 4.0;
    qreal m_eraserRadius = 14.0;

    // 荧光笔实际笔宽与笔刷面板预览保持同一公式（随线宽滑块变化）
    qreal highlighterWidth() const { return qBound(14.0, m_width * 1.6, 60.0); }

    QList<Stroke> m_strokes;
    QList<Stroke> m_fading;      // 清屏时正在淡出的旧墨迹
    QRectF m_fadingBounds;       // m_fading 的总包围盒（淡出动画逐帧局部重绘范围）
    qreal m_inkOpacity = 1.0;
    QStack<Action> m_undo, m_redo;

    // 按页墨迹桶：放映中每页独立保存笔迹与撤销栈；-1 = 桌面/未知页
    QHash<int, SlideInk> m_slides;
    int m_slideIndex = -1;

    Stroke m_current;
    bool m_drawing = false;
    bool m_erasing = false;
    QPointF m_lastErasePos;
    QList<Stroke> m_pendingEraseStrokes;
    QList<int> m_pendingEraseIndices;

    // 多点触控状态：每个触点独立笔迹，互不串联；
    // 触点抬起按 id 结算，绝不影响其他触点的绘制
    QHash<qint64, Stroke> m_touchStrokes;    // 活跃触点 id → 未完成笔迹
    QHash<qint64, QPointF> m_touchErasePos;  // 活跃橡皮触点 id → 上次擦除位置
    int m_touchEraseCount = 0;               // 活跃橡皮触点数（多指橡皮共享一个撤销会话）

    // 已提交笔迹渲染缓存：与 m_strokes 一一对应的光栅化结果。
    // 撤销栈/翻页桶/触控状态机均不感知此层；失效后惰性全量重建。
    QImage m_inkCache;
    bool m_cacheValid = false;

    friend class TestOverlayTouch;  // 单元测试访问缓存内部（仅测试工程编译）
    friend class BenchP4;           // 性能 bench 访问位图缓存内部（仅 bench 工程编译）
    friend class Ui3SelfTest;       // UI-3 候选自测读取笔迹内部状态（仅候选自测路径编译）
};
