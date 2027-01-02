#pragma once
// LumaInk (原 WGR - Writing Glass Realtime) | 开发者：WGR | GPL-3.0-or-later
#include <atomic>
#include <QObject>
#include <QString>
#include "Common.h"

class Overlay;
class ToolbarShell;
class QAction;
class QMenu;
class QTimer;
class QSystemTrayIcon;
class QWidget;
class QNetworkAccessManager;
class QNetworkReply;
class Ui3SelfTest;
class Ui4SelfTest;
class Settings2SelfTest;
class MajorUpdateDialog;

// 应用控制器：无可见主窗口，负责启动须知、批注层、工具栏与托盘的联动
class MainWindow : public QObject {
    Q_OBJECT
public:
    explicit MainWindow(QObject *parent = nullptr);
    ~MainWindow() override;

    // 弹出使用须知；返回 false 表示用户不同意，调用方应直接退出进程
    bool start();

private slots:
    void applyTool(Tool t);
    void onToolSelected(int tool);
    void onToggleAnnotation();
    void onStateChanged();
    void onQuit();
    void onTrayQuit();           // 托盘右键菜单“退出 LumaInk”：唯一允许守护退出的入口
    void onTrayRestart();        // 托盘右键菜单“重启 LumaInk”：由守护原进程重新拉起
    void refreshSystemTheme();   // 跟随系统时轮询/同步 Windows 深浅主题
    void checkSlideshow();      // 轮询 Office 放映窗口，自动进入/退出放映模式
    void exitSlideshow();       // 向放映窗口发送 Esc，结束放映
    void flipSlide(int delta);  // 向放映窗口发送翻页键：+1 下一页 / -1 上一页
    void onSlideInfo(int cur, int total, bool fake); // 后台线程取回页码后刷新翻页条与按页墨迹（fake=模拟器假页码，不参与放映检测准绳）

private:
    QString settingsPath() const;
    void refocusOverlay();
    void raiseTopmost(QWidget *w);
    void setAutostart(bool on); // 开机自启：HKCU Run 键 + settings.ini 记录
    void applyDefaultSettings(); // Settings-2：恢复可配置默认值（不触碰自启/界面模式/EULA）
    void applyTheme(bool dark, bool persist = true); // 应用深浅主题并同步桥/弹窗
    void setFollowSystemTheme(bool enabled);         // 开启/关闭跟随系统（默认开启）
    bool systemThemeIsDark() const;                  // 读取 Windows AppsUseLightTheme（隔离测试可文件注入）
    void checkForUpdates(bool manual); // LumaInk：检查 GitHub Releases 最新发行版
    void onUpdateReply(QNetworkReply *reply);
    void showMajorUpdateIfNeeded(); // UI-5：首次打开发行版显示“重大更新”液态玻璃弹窗
    bool isSelfTestRun() const; // 隔离/自动化自测中跳过自动联网检查
    void startGuard();          // 守护：启动/确认 WGRGuard.exe 正在监控本进程
    void trySpawnGuard();       // 延迟复查后真正拉起 WGRGuard.exe
#ifdef Q_OS_WIN
    bool guardMutexExists() const;
    void signalGracefulExit();
    bool hasRestartEvent() const { return m_restartEvent != nullptr; }
    void *m_gracefulExitEvent = nullptr; // Local\LumaInk.GracefulExit.<pid>
    void *m_restartEvent = nullptr;      // Local\LumaInk.Restart.<pid>
#endif
    quintptr findSlideshowWindow(); // 查找 PowerPoint 放映窗口句柄
    // 按固定次序重申置顶：批注层 < 工具栏 < 箭头 < 翻页条
    // force=false 为看门狗周期调用：非放映态降频（约 2s 一次），放映态保持 500ms
    void pinZOrder(bool force = true);
    int m_pinTick = 0;          // 看门狗降频计数（非放映态每 4 拍执行一次置顶重申）
    int m_debounceCount = 0;    // 放映状态防抖：连续 2 个检测周期一致才切换模式
    bool m_debounceDetect = false; // 防抖期间缓存的检测结果

    // 放映页码后台轮询线程：COM 调用绝不占用 GUI 线程，
    // PowerPoint 忙碌（渲染墨迹/弹窗）时界面不再被卡死
    class SlidePoller;
    SlidePoller *m_poller = nullptr;

    Overlay *m_overlay = nullptr;
    ToolbarShell *m_toolbar = nullptr;   // M3：统一工具栏壳（classic=旧 Toolbar / modern=QML）
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    QAction *m_autostartAction = nullptr;
    QAction *m_trayRestartAction = nullptr;
    QAction *m_trayQuitAction = nullptr;
    QTimer *m_officeTimer = nullptr;
    QTimer *m_systemThemeTimer = nullptr;
    bool m_followSystemTheme = true; // ui/followSystemTheme（LumaInk v1.3 默认开启）
    bool m_darkTheme = true;         // 当前生效主题
    bool m_lastObservedSystemDark = false;
    bool m_systemThemeSeen = false;
    Tool m_lastDrawTool = Tool::Pen;
    bool m_slideshow = false;
    bool m_slideshowAuto = true;   // Settings-2：ui/slideshowAuto（关闭时不做 PowerPoint 自动联动）
    bool m_autoCheckUpdate = true; // UI-5 发行版：ui/autoCheckUpdate
    QNetworkAccessManager *m_updateNet = nullptr;
    bool m_updateCheckRunning = false;
    MajorUpdateDialog *m_majorUpdateDialog = nullptr; // UI-5 重大更新弹窗（m3 构建使用）
    quintptr m_showHwnd = 0;    // 当前 PowerPoint 放映窗口句柄
    qint64 m_lastSlideInfoMs = 0; // 最近一次 COM 成功读到页码的时间（放映检测的准绳）

    // UI-3 进程内候选自测：仅在 --ui3-selftest 模式启用，用于拦截隐藏桌面中
    // 不应实际注入到用户桌面的 OS 按键，并记录翻页/退出请求；正常运行恒为 false。
    friend class Ui3SelfTest;
    friend class Ui4SelfTest;
    friend class Settings2SelfTest;
    bool m_ui3BlockOsInput = false;
    int m_ui3LastFlip = 0;
    int m_ui3FlipCount = 0;
    int m_ui3ExitCount = 0;
};
