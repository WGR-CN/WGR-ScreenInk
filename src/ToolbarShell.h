#pragma once
// WGR - Writing Glass Realtime | GPL-3.0-or-later
// M3 生产集成：工具栏统一入口。
// - classic：旧 Toolbar 原类零修改，Shell 纯转发（默认，即回退路径）
// - modern ：QmlToolbar（#ifdef WGR_QML_UI 才可用；未编译时自动回退 classic）
// MainWindow 对工具栏的全部交互走本壳，接口与旧 Toolbar 一致。
#include <QColor>
#include <QObject>
#include "Common.h"

class Toolbar;
class QmlToolbar;

class ToolbarShell : public QObject {
    Q_OBJECT
public:
    // mode: "classic" | "modern"（settings.ini ui/mode）
    // 非法值 / modern 未编译：回退 classic 并告警
    static ToolbarShell *create(const QString &mode, QObject *parent);
    ~ToolbarShell() override;

    bool isModern() const { return m_implModern; }
    QmlToolbar *modernToolbar() const { return m_modern; }   // Settings-2 自测与宿主持久化入口

    // ---- 与旧 Toolbar 一致的宿主接口 ----
    void setActive(Tool t);
    void setColor(const QColor &c);
    void setWidth(qreal w);
    void setUndoRedo(bool undo, bool redo);
    void setPageInfo(int current, int total);
    void placeBottomCenter();
    void placeBottomEdge();
    void showAnimated();
    void setSlideshowMode(bool on);
    void collapse();
    void expand();
    void showCollapsed();
    void setAutostart(bool on);         // 推送自启状态（modern 桥属性；classic 无操作）
    void setDarkTheme(bool dark);       // 推送深浅主题（modern 有效；classic 无操作）
    void setFollowSystemTheme(bool enabled); // LumaInk v1.3：跟随系统主题状态桥镜像
    void setGlassMode(const QString &mode); // UI-4：modern 玻璃模式 auto/on/off（classic 无操作）
    void setStartupCollapsed(bool collapsed); // Settings-2：启动收起状态桥镜像
    void setSlideshowAuto(bool enabled);      // Settings-2：放映自动联动桥镜像
    void setDefaultTool(int tool);            // Settings-2：默认批注工具桥镜像
    void setAutoCheckUpdate(bool enabled);    // UI-5 发行版：关于页自动检查更新
    void setUpdaterStatus(const QString &status);
    void openSettings();                // 打开设置中心（modern 有效；classic 无操作）
    bool isCollapsed() const;
    bool isShown() const;
    void enforceTopmost();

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
    void autostartToggleRequested();
    void themeChanged(bool dark);
    void themeRequested(bool dark);
    void followSystemThemeRequested(bool enabled);
    // Settings-2：设置中心请求转发（classic 无操作）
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

private:
    friend class Ui4SelfTest;
    explicit ToolbarShell(QObject *parent = nullptr);
    void bindForward(Toolbar *classic);
    void bindForward(QmlToolbar *modern);

    Toolbar *m_classic = nullptr;
    QmlToolbar *m_modern = nullptr;
    bool m_implModern = false;
};
