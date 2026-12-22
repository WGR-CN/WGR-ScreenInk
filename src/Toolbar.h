#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR
#include <QColor>
#include <QHash>
#include <QPointer>
#include <QWidget>
#include "Common.h"

class EdgeHandle;
class QButtonGroup;
class QFrame;
class QParallelAnimationGroup;
class QSlider;
class QToolButton;

// 可拖动的浮动工具栏（独立置顶窗口，液态玻璃风格，默认停靠在任务栏上方）
class Toolbar : public QWidget {
    Q_OBJECT
public:
    explicit Toolbar(QWidget *parent = nullptr);

    void setActive(Tool t);                 // 蓝色胶囊指示条滑动到对应工具
    void setColor(const QColor &c);          // 高亮当前颜色
    void setWidth(qreal w);                 // 同步粗细滑块
    void setUndoRedo(bool undo, bool redo); // 撤销/重做可用性
    void placeBottomCenter();               // 放到主屏任务栏上方居中
    void placeBottomEdge();                 // 紧贴主屏最下沿居中（Office 放映模式）
    void showAnimated();                    // 显示并播放“向上滑入 + 淡入”动画
    void setSlideshowMode(bool on);         // Office 放映模式：贴屏幕最下方，显示“退出放映”
    void collapse();                        // 收起：向下淡出，屏幕两侧显示向内箭头
    void expand();                          // 从底部淡入恢复
    void showCollapsed();                   // 启动即贴边：不播动画，仅显示两侧箭头
    bool isCollapsed() const { return m_collapsed; }
    void enforceTopmost();                  // 置顶看门狗：重新压过 PowerPoint 放映等 TOPMOST 窗口

signals:
    void toolSelected(int tool);
    void colorSelected(const QColor &color);
    void widthSelected(qreal width);
    void undoRequested();
    void redoRequested();
    void clearRequested();
    void quitRequested();
    void exitSlideshowRequested();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    QToolButton *makeToolButton(const QString &text, Tool tool, const QString &tip);
    QToolButton *makeActionButton(const QString &text, const QString &tip);
    QToolButton *makeColorButton(const QColor &c);
    QFrame *makeSeparator();
    void refreshColorHighlight();
    void positionIndicator(bool animate);
    void syncLayout();                       // 同步失效并激活布局，再取正确尺寸
    QPoint bottomCenterPos() const;          // 任务栏上方居中的目标坐标
    QPoint bottomEdgePos() const;            // 屏幕最下沿居中的目标坐标
    void slideTo(const QPoint &target);      // 平滑滑动到目标位置
    void showHandles();                      // 显示屏幕两侧的展开箭头
    void hideHandles();

    QFrame *m_panel = nullptr;
    QFrame *m_toolContainer = nullptr;
    QFrame *m_indicator = nullptr;
    QButtonGroup *m_toolGroup = nullptr;
    QHash<int, QToolButton *> m_toolButtons;
    QHash<QToolButton *, QColor> m_colorButtons;
    QToolButton *m_moreColor = nullptr;
    QSlider *m_widthSlider = nullptr;
    QToolButton *m_undoBtn = nullptr;
    QToolButton *m_redoBtn = nullptr;
    QToolButton *m_exitShowBtn = nullptr;    // 仅 Office 放映模式显示
    QColor m_color = QColor("#FF3B30");
    Tool m_active = Tool::Cursor;
    bool m_dragging = false;
    QPoint m_dragOffset;
    bool m_slideshow = false;
    bool m_hasNormalPos = false;
    QPoint m_normalPos;                      // 进入放映前的位置
    bool m_collapsed = false;
    bool m_modeChanged = false;              // 收起期间放映状态发生了变化
    QPoint m_posBeforeCollapse;              // 收起前的位置，展开时恢复
    QPointer<QParallelAnimationGroup> m_toggleAnim; // 当前收起/展开动画（防新旧动画打架）
    EdgeHandle *m_leftHandle = nullptr;      // 屏幕左缘的向内箭头
    EdgeHandle *m_rightHandle = nullptr;     // 屏幕右缘的向内箭头
};
