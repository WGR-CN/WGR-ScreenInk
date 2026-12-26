#pragma once
// WGR - Writing Glass Realtime | GPL-3.0-or-later
// M3 生产集成：QML 现代工具栏容器。对外暴露与旧 Toolbar 完全一致的接口，
// 由 ToolbarShell 按 ui/mode 选择实例化；MainWindow 其余逻辑无需感知实现。
// 窗口几何：容器窗口尺寸随 QML 状态（pill / 弹层展开 / 收起细条）变化，
// pill 视觉底缘锚点固定，弹层向上扩展，透明区域始终不遮挡桌面。
#include <QColor>
#include <QRect>
#include <QWidget>
#include "Common.h"

class QAbstractAnimation;
class QQuickWidget;
class WgrBridge;

class QmlToolbar : public QWidget {
    Q_OBJECT
public:
    explicit QmlToolbar(QWidget *parent = nullptr);
    ~QmlToolbar() override;

    // ---- 与旧 Toolbar 完全一致的宿主接口 ----
    void setActive(Tool t);
    void setColor(const QColor &c);
    void setWidth(qreal w);
    void setUndoRedo(bool undo, bool redo);
    void setPageInfo(int current, int total);
    void placeBottomCenter();               // 任务栏上方居中
    void placeBottomEdge();                 // 屏幕最下沿居中（放映模式）
    void showAnimated();                    // 显示（QML 侧淡入由状态驱动）
    void setSlideshowMode(bool on);
    void collapse();
    void expand();
    void showCollapsed();                   // 启动即贴边收起
    void setAutostart(bool on);             // 宿主推送当前自启状态
    void setDarkTheme(bool dark);           // 宿主推送当前深浅主题
    void openSettings();                    // 托盘菜单打开设置中心（收起/隐藏则先展开）
    bool isCollapsed() const { return m_collapsed; }
    bool isShown() const { return isVisible(); }
    void enforceTopmost();                  // 置顶看门狗：重新压过放映窗口等 TOPMOST

signals:
    void toolSelected(int tool);
    void colorSelected(const QColor &color);
    void widthSelected(qreal width);
    void undoRequested();
    void redoRequested();
    void clearRequested();
    void quitRequested();
    void exitSlideshowRequested();
    void pageFlipRequested(int delta);
    void autostartToggleRequested();        // QML 菜单切换开机自启（宿主回写 setAutostart）
    void themeChanged(bool dark);           // QML 内切换深浅主题（宿主即时写入 settings）

protected:
    bool eventFilter(QObject *watched, QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

    // Tool 枚举 <-> QML 语义编号映射（见 .cpp）

private:
    void syncWindowGeometry();              // 依据 QML 根尺寸 + 底缘锚点摆放窗口
    int pillBottomOffset() const;           // pill 视觉底缘在窗口内的偏移
    void updateHandlesGeometry();           // 两侧收起箭头贴屏幕左右边缘垂直居中
    void stopAnim();                        // 停止进行中的展开/收起动效
    void showHandlesAnimated();             // 两侧贴边箭头淡入
    void finishCollapse();                  // 收起动效完成后的最终状态
    QQuickWidget *m_view = nullptr;
    WgrBridge *m_bridge = nullptr;
    qreal m_anchorBottom = 0;               // pill 视觉底缘的屏幕 y（place* 更新）
    bool m_collapsed = false;
    bool m_slideshow = false;
    bool m_lightMode = false;               // 收起箭头配色跟随系统主题（一次读取）
    QAbstractAnimation *m_anim = nullptr;   // 窗口展开/收起动效（UI-2）
    QRect m_animTargetRect;
    class EdgeHandle;
    EdgeHandle *m_leftHandle = nullptr;
    EdgeHandle *m_rightHandle = nullptr;
};
