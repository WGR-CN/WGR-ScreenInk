#pragma once
// WGR - Writing Glass Realtime | GPL-3.0-or-later
// M3 生产集成：QML 现代工具栏容器。对外暴露与旧 Toolbar 完全一致的接口，
// 由 ToolbarShell 按 ui/mode 选择实例化；MainWindow 其余逻辑无需感知实现。
// 窗口几何：容器窗口尺寸随 QML 状态（pill / 弹层展开 / 收起细条）变化，
// pill 视觉底缘锚点固定，弹层向上扩展，透明区域始终不遮挡桌面。
#include <QColor>
#include <QImage>
#include <QRect>
#include <QVariantList>
#include <QVector>
#include <QWidget>
#include "Common.h"
#include "glass/GlassBackdropWindow.h"

class QAbstractAnimation;
class QTimer;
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
    // 放映模式屏幕左右两侧的伪玻璃翻页条（供隔离自测核验几何/显隐/点击）
    QWidget *leftSlidePager() const;
    QWidget *rightSlidePager() const;
    void placeBottomCenter();               // 任务栏上方居中
    void placeBottomEdge();                 // 屏幕最下沿居中（放映模式）
    void showAnimated();                    // 显示（QML 侧淡入由状态驱动）
    void setSlideshowMode(bool on);
    void collapse();
    void expand();
    void showCollapsed();                   // 启动即贴边收起
    void setAutostart(bool on);             // 宿主推送当前自启状态
    void setDarkTheme(bool dark);           // 宿主推送当前深浅主题
    void setFollowSystemTheme(bool enabled); // LumaInk v1.3：是否跟随系统深浅主题
    void setGlassMode(const QString &mode); // UI-4：玻璃模式 auto/on/off（同时回写桥供设置中心显示）
    void setStartupCollapsed(bool collapsed); // Settings-2：启动收起状态（桥镜像）
    void setSlideshowAuto(bool enabled);    // Settings-2：放映自动联动状态（桥镜像）
    void setDefaultTool(int tool);          // Settings-2：默认批注工具（C++ Tool 枚举）
    void setAutoCheckUpdate(bool enabled);  // UI-5 发行版：关于页自动检查更新
    void setUpdaterStatus(const QString &status);
    void openSettings();                    // 托盘菜单打开设置中心（收起/隐藏则先展开）
    bool isCollapsed() const { return m_collapsed; }
    bool isShown() const { return isVisible(); }
    void enforceTopmost();                  // 置顶看门狗：重新压过放映窗口等 TOPMOST

    // ---- UI-4：实时 GPU Liquid Glass 集成（auto / on / off，失败自动回退伪玻璃） ----
    QString glassMode() const { return m_glassMode; }
    bool glassLive() const { return m_glassLive; }
    bool glassWarmup() const { return m_glassWarmup; }
    bool glassGlOk() const;
    QString glassGlInfo() const;
    QString glassBackend() const;
    QString glassFallbackReason() const { return m_glassFallbackReason; }
    int glassRegionCount() const;
    const QVector<GlassRegionLogical> &glassRegions() const { return m_glassRegions; }
    QImage glassGrabFramebuffer();
    GlassBackdropWindow *glassWindow() const { return m_glass; }
    // 仅隔离自测：在玻璃启动前注入测试背景窗口（窗口 DC 采样路径）；生产保持 nullptr
    void setGlassTestBackdropWindow(WId hwnd);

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
    void themeChanged(bool dark);           // 兼容旧监听：保留信号声明，但不再由宿主 setDarkTheme 触发
    void themeRequested(bool dark);         // 用户手动切换深浅主题（自动关闭跟随系统）
    void followSystemThemeRequested(bool enabled); // 用户切换“跟随系统”开关
    // Settings-2：设置中心请求（宿主校验 + 落盘 + 回写桥）
    void glassModeRequested(const QString &mode);
    void startupCollapsedRequested(bool collapsed);
    void slideshowAutoRequested(bool enabled);
    void defaultToolRequested(int tool);
    void settingsColorRequested(const QColor &color);
    void settingsWidthRequested(qreal width);
    void resetPenDefaultsRequested();
    void resetSettingsRequested();
    void autoCheckUpdateRequested(bool enabled);
    void checkUpdateRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void moveEvent(QMoveEvent *e) override;

    // Tool 枚举 <-> QML 语义编号映射（见 .cpp）

private:
    void syncWindowGeometry();              // 依据 QML 根尺寸 + 底缘锚点摆放窗口
    int pillBottomOffset() const;           // pill 视觉底缘在窗口内的偏移
    void updateHandlesGeometry();           // 两侧收起箭头贴屏幕左右边缘垂直居中
    void stopAnim();                        // 停止进行中的展开/收起动效
    void showHandlesAnimated();             // 两侧贴边箭头淡入
    void finishCollapse();                  // 收起动效完成后的最终状态
    // 问题 2：弹层打开时，点击工具栏窗口外任意处关闭弹层（不吞点击）
    void updateOutsideClickHook();          // 按弹层开合状态安装/卸载窗口外点击监听
#ifdef Q_OS_WIN
    static LRESULT CALLBACK outsideMouseHookProc(int nCode, WPARAM wParam, LPARAM lParam);
    void *m_outsideHook = nullptr;          // HHOOK（WH_MOUSE_LL），弹层打开期间有效
#endif
    bool m_outsideAppFilter = false;        // qApp 事件过滤器：本应用其它窗口的点击/触控

    // ---- UI-4 玻璃生命周期 ----
    void startGlassWarmup();
    void activateGlassLive();
    void fallbackToPseudo(const QString &reason, bool permanent = true);
    void syncGlassPresentation();
    void syncGlassRegions(const QVariantList &regions);
    void updateGlassTheme(bool dark);
    void glassWatchTick();
    void destroyGlassNow();
    void scheduleDestroyGlass();
    void logGlass(const QString &msg);
    QQuickWidget *m_view = nullptr;
    WgrBridge *m_bridge = nullptr;
    qreal m_anchorBottom = 0;               // pill 视觉底缘的屏幕 y（place* 更新）
    bool m_collapsed = false;
    bool m_slideshow = false;
    bool m_lightMode = false;               // 收起箭头配色跟随 WGR ui/theme（UI-5）
    QAbstractAnimation *m_anim = nullptr;   // 窗口展开/收起动效（UI-2）
    QRect m_animTargetRect;
    class EdgeHandle;
    EdgeHandle *m_leftHandle = nullptr;
    EdgeHandle *m_rightHandle = nullptr;
    class SlidePager;
    SlidePager *m_pagerLeft = nullptr;      // 放映时屏幕左缘翻页条（▲/页码/▼）
    SlidePager *m_pagerRight = nullptr;     // 放映时屏幕右缘翻页条（▲/页码/▼）

    // UI-4 玻璃状态
    GlassBackdropWindow *m_glass = nullptr;
    QTimer *m_glassWatch = nullptr;
    QString m_glassMode = QStringLiteral("auto");
    QString m_glassFallbackReason;
    bool m_glassLive = false;
    bool m_glassWarmup = false;
    bool m_glassPermanentFail = false;
    bool m_glassTestDelay = false;
    qint64 m_glassWarmupStartMs = 0;
    qint64 m_glassLastOkMs = 0;
    quint64 m_lastGlassSampleCount = 0;
    QVector<GlassRegionLogical> m_glassRegions;
    quintptr m_testCaptureHwnd = 0;
};
