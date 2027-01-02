// LumaInk (原 WGR - Writing Glass Realtime) | 开发者：WGR | GPL-3.0-or-later
#include "MainWindow.h"

#include "EulaDialog.h"
#include "Overlay.h"
#include "Toolbar.h"
#include "ToolbarShell.h"
#ifdef WGR_QML_UI
#include "MajorUpdateDialog.h"
#endif

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QStyleHints>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSettings>
#include <QVersionNumber>
#include <QSignalBlocker>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>

// 查找 PowerPoint 幻灯片放映窗口：放映窗口类名固定为 "screen class"（Microsoft 365 / 2013+），
// 兜底匹配标题同时含 PowerPoint 与“幻灯片放映 / Slide Show”的可见窗口
static BOOL CALLBACK enumSlideshowProc(HWND h, LPARAM lp) {
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    HWND *out = reinterpret_cast<HWND *>(lp);
    WCHAR cls[64] = {0};
    GetClassNameW(h, cls, 63);
    if (_wcsicmp(cls, L"screen class") == 0) {
        *out = h;
        return FALSE;
    }
    WCHAR title[256] = {0};
    GetWindowTextW(h, title, 255);
    if (wcsstr(title, L"PowerPoint") &&
        (wcsstr(title, L"幻灯片放映") || wcsstr(title, L"Slide Show"))) {
        *out = h;
        return FALSE;
    }
    return TRUE;
}

// 调试日志（与 Overlay 的 debugLog 同规则：WGR_DEBUG 开启时写 exe 目录 wgr-debug.log）
static void debugLogMain(const QString &msg) {
    static const bool enabled = qEnvironmentVariableIsSet("WGR_DEBUG")
                                || QFile::exists(QDir(QCoreApplication::applicationDirPath()).filePath("WGR_DEBUG"));
    if (!enabled) return;
    QFile f(QDir(QCoreApplication::applicationDirPath()).filePath("wgr-debug.log"));
    if (!f.open(QIODevice::Append | QIODevice::Text)) return;
    QTextStream(&f) << QDateTime::currentDateTime().toString("HH:mm:ss.zzz") << "  " << msg << "\n";
}

#ifdef Q_OS_WIN
// ---- PowerPoint / WPS 演示 COM 晚绑定辅助：读取放映中的当前页与总页数 ----
struct ComDisp {
    IDispatch *p = nullptr;
    ~ComDisp() { if (p) p->Release(); }
};

static bool dispGet(IDispatch *d, const OLECHAR *name, VARIANT *out) {
    if (!d) return false;
    DISPID id = DISPID_UNKNOWN;
    OLECHAR *n = const_cast<OLECHAR *>(name);
    if (FAILED(d->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id))) return false;
    DISPPARAMS dp = {nullptr, nullptr, 0, 0};
    return SUCCEEDED(d->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT,
                               DISPATCH_PROPERTYGET | DISPATCH_METHOD, &dp, out, nullptr, nullptr));
}

static bool dispGetAt(IDispatch *d, const OLECHAR *name, long index, VARIANT *out) {
    if (!d) return false;
    DISPID id = DISPID_UNKNOWN;
    OLECHAR *n = const_cast<OLECHAR *>(name);
    if (FAILED(d->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id))) return false;
    VARIANT arg;
    VariantInit(&arg);
    arg.vt = VT_I4;
    arg.lVal = index;
    DISPPARAMS dp;
    dp.rgvarg = &arg;
    dp.rgdispidNamedArgs = nullptr;
    dp.cArgs = 1;
    dp.cNamedArgs = 0;
    return SUCCEEDED(d->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT,
                               DISPATCH_PROPERTYGET | DISPATCH_METHOD, &dp, out, nullptr, nullptr));
}

static bool getDispatch(IDispatch *d, const OLECHAR *name, ComDisp &out) {
    VARIANT v;
    VariantInit(&v);
    if (!dispGet(d, name, &v)) return false;
    if (v.vt != VT_DISPATCH || !v.pdispVal) { VariantClear(&v); return false; }
    out.p = v.pdispVal;
    v.pdispVal = nullptr;
    VariantClear(&v);
    return true;
}

static bool getDispatchAt(IDispatch *d, const OLECHAR *name, long index, ComDisp &out) {
    VARIANT v;
    VariantInit(&v);
    if (!dispGetAt(d, name, index, &v)) return false;
    if (v.vt != VT_DISPATCH || !v.pdispVal) { VariantClear(&v); return false; }
    out.p = v.pdispVal;
    v.pdispVal = nullptr;
    VariantClear(&v);
    return true;
}

static bool getInt(IDispatch *d, const OLECHAR *name, int &out) {
    VARIANT v;
    VariantInit(&v);
    if (!dispGet(d, name, &v)) return false;
    bool ok = false;
    if (v.vt == VT_I4) { out = v.lVal; ok = true; }
    else if (v.vt == VT_I2) { out = v.iVal; ok = true; }
    VariantClear(&v);
    return ok;
}
#endif
#endif

#ifdef Q_OS_WIN
// 从 PowerPoint（或 WPS 演示）COM 读取放映中的当前页/总页数；
// 只允许在页码轮询线程调用（该线程拥有自己的 COM 单元），绝不占用 GUI 线程
static bool fetchSlideInfoCOM(int &cur, int &total) {
    const wchar_t *progids[] = {L"PowerPoint.Application", L"KWPP.Application"};
    for (const wchar_t *progid : progids) {
        CLSID clsid;
        if (FAILED(CLSIDFromProgID(progid, &clsid))) continue;
        IUnknown *unk = nullptr;
        if (FAILED(GetActiveObject(clsid, nullptr, &unk))) continue;
        ComDisp app;
        const HRESULT hr = unk->QueryInterface(IID_IDispatch, reinterpret_cast<void **>(&app.p));
        unk->Release();
        if (FAILED(hr) || !app.p) continue;
        ComDisp shows;
        if (!getDispatch(app.p, L"SlideShowWindows", shows) || !shows.p) continue;
        int showCount = 0;
        if (!getInt(shows.p, L"Count", showCount) || showCount < 1) continue;
        ComDisp show;
        if (!getDispatchAt(shows.p, L"Item", 1, show) || !show.p) continue;
        ComDisp view;
        ComDisp pres;
        if (!getDispatch(show.p, L"View", view) || !view.p) continue;
        if (!getDispatch(show.p, L"Presentation", pres) || !pres.p) continue;
        ComDisp slides;
        if (!getDispatch(pres.p, L"Slides", slides) || !slides.p) continue;
        int pos = 0;
        int n = 0;
        if (!getInt(view.p, L"CurrentShowPosition", pos)) continue;
        if (!getInt(slides.p, L"Count", n)) continue;
        if (pos < 1 || n < 1) continue;
        cur = pos;
        total = n;
        return true;
    }
    return false;
}

// 放映页码后台轮询线程：PowerPoint 忙碌时 COM 调用会阻塞，
// 放在后台线程保证 GUI（批注、翻页条、工具栏）永不因此卡死
class MainWindow::SlidePoller : public QThread {
public:
    explicit SlidePoller(QObject *target) : m_target(target) {}
    std::atomic<bool> active{false};

protected:
    void run() override {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);  // 本线程独立的 COM 单元
        while (!isInterruptionRequested()) {
            if (active.load()) {
                int cur = 0;
                int total = 0;
                bool ok = false;
                bool fake = false;
                // 测试钩子（仅调试模式）：exe 目录 WGR_DEBUG 存在时，
                // 优先读取 WGR_TEST_SLIDE（内容形如 "2/5"）作为假页码，
                // 用于无 PowerPoint COM 的环境（放映模拟器）回归按页墨迹逻辑；
                // 避免测试机上无 PowerPoint 时 GetActiveObject 阻塞数秒拖慢测试。
                // 假页码必须打标：放映检测的 COM 准绳只信真实读数，否则模拟器会毒化检测。
                if (QFile(QCoreApplication::applicationDirPath() + "/WGR_DEBUG").exists()) {
                    QFile tf(QCoreApplication::applicationDirPath() + "/WGR_TEST_SLIDE");
                    if (tf.open(QIODevice::ReadOnly | QIODevice::Text)) {
                        const QStringList parts = QString::fromUtf8(tf.readLine()).trimmed().split('/');
                        cur = parts.value(0).toInt();
                        total = parts.value(1).toInt();
                        if (total < 1) total = 1;
                        ok = cur >= 1;
                        fake = true;
                    }
                }
                if (!ok) ok = fetchSlideInfoCOM(cur, total);
                if (ok)
                    QMetaObject::invokeMethod(m_target, "onSlideInfo", Qt::QueuedConnection,
                                              Q_ARG(int, cur), Q_ARG(int, total), Q_ARG(bool, fake));
                msleep(500);
            } else {
                msleep(200);
            }
        }
        CoUninitialize();
    }

private:
    QObject *m_target = nullptr;
};
#endif

MainWindow::MainWindow(QObject *parent) : QObject(parent) {
#ifdef Q_OS_WIN
    // 守护握手事件：仅托盘右键“退出 LumaInk”会 SetEvent；守护据此区分正常退出与非正常关闭。
    // 事件名带 PID，避免用户退出后立刻重启时的旧事件干扰。
    const DWORD selfPid = GetCurrentProcessId();
    const QString evName =
        QStringLiteral("Local\\LumaInk.GracefulExit.%1").arg(selfPid);
    m_gracefulExitEvent =
        CreateEventW(nullptr, TRUE, FALSE, reinterpret_cast<LPCWSTR>(evName.utf16()));
    // 托盘“重启 LumaInk”：向守护发出受控重启信号，守护保持存活并拉起新实例。
    const QString restartName =
        QStringLiteral("Local\\LumaInk.Restart.%1").arg(selfPid);
    m_restartEvent =
        CreateEventW(nullptr, TRUE, FALSE, reinterpret_cast<LPCWSTR>(restartName.utf16()));
#endif
}

MainWindow::~MainWindow() {
#ifdef Q_OS_WIN
    if (m_gracefulExitEvent) {
        CloseHandle(m_gracefulExitEvent);
        m_gracefulExitEvent = nullptr;
    }
    if (m_restartEvent) {
        CloseHandle(m_restartEvent);
        m_restartEvent = nullptr;
    }
#endif
    // 先停页码轮询线程再析构子对象，避免线程仍在引用 GUI 对象
    if (m_poller) {
        m_poller->active.store(false);
        m_poller->requestInterruption();
        m_poller->quit();
        m_poller->wait(2000);
    }
    if (m_majorUpdateDialog) {
        delete m_majorUpdateDialog;
        m_majorUpdateDialog = nullptr;
    }
    delete m_trayMenu;
}

QString MainWindow::settingsPath() const {
    return QDir(QCoreApplication::applicationDirPath()).filePath("settings.ini");
}

static QVersionNumber parseVersionTag(const QString &raw) {
    QString s = raw.trimmed();
    if (s.startsWith('v', Qt::CaseInsensitive)) s.remove(0, 1);
    QList<int> parts;
    const QStringList segs = s.split('.', Qt::SkipEmptyParts);
    for (const QString &seg : segs) {
        int n = 0;
        int digits = 0;
        while (digits < seg.size() && seg.at(digits).isDigit()) {
            n = n * 10 + seg.at(digits).digitValue();
            ++digits;
        }
        if (digits == 0) break;
        parts.append(n);
    }
    return QVersionNumber(parts);
}

bool MainWindow::isSelfTestRun() const {
    const QStringList args = QCoreApplication::arguments();
    for (const QString &a : args) {
        if (a.startsWith("--ui3-") || a.startsWith("--ui4-")
            || a.startsWith("--settings2-"))
            return true;
    }
    return false;
}

#ifdef Q_OS_WIN
bool MainWindow::guardMutexExists() const {
    HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\LumaInkGuard_SingleInstance_v1");
    if (!h) return false;
    CloseHandle(h);
    return true;
}

void MainWindow::signalGracefulExit() {
    if (m_gracefulExitEvent) {
        SetEvent(m_gracefulExitEvent);
        debugLogMain("guard: tray exit -> graceful signal");
    }
}
#endif

void MainWindow::trySpawnGuard() {
#ifdef Q_OS_WIN
    if (isSelfTestRun()) return;
    if (qEnvironmentVariableIsSet("WGR_DISABLE_GUARD")) return;
    if (guardMutexExists()) return; // 已有守护在监控本进程（例如守护拉起的重启）
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString guardPath = QDir(appDir).filePath(QStringLiteral("LumaInkGuard.exe"));
    if (!QFile::exists(guardPath)) {
        debugLogMain(QStringLiteral("guard: LumaInkGuard.exe not found, guard skipped"));
        return;
    }
    const qint64 pid = GetCurrentProcessId();
    QStringList args;
    args << QStringLiteral("--pid") << QString::number(pid)
         << QStringLiteral("--path") << QCoreApplication::applicationFilePath()
         << QStringLiteral("--log") << QDir(appDir).filePath(QStringLiteral("lumaink-guard.log"));
    qint64 guardPid = 0;
    const bool ok = QProcess::startDetached(guardPath, args, appDir, &guardPid);
    debugLogMain(QStringLiteral("guard: spawn ok=%1 guardPid=%2 wgrPid=%3")
                     .arg(ok ? 1 : 0).arg(guardPid).arg(pid));
    if (!ok) {
        debugLogMain(QStringLiteral("guard: spawn failed"));
    }
#else
    Q_UNUSED(0);
#endif
}

void MainWindow::startGuard() {
#ifdef Q_OS_WIN
    if (isSelfTestRun()) return;
    if (qEnvironmentVariableIsSet("WGR_DISABLE_GUARD")) {
        debugLogMain(QStringLiteral("guard: disabled by WGR_DISABLE_GUARD"));
        return;
    }
    if (guardMutexExists()) {
        debugLogMain(QStringLiteral("guard: already active, defer check"));
        // 正常退出后立刻重启的短暂窗口：旧守护正在收尾，1.5s 后再确认是否需要拉起
        QTimer::singleShot(1500, this, [this] { trySpawnGuard(); });
        return;
    }
    trySpawnGuard();
#endif
}

void MainWindow::checkForUpdates(bool manual) {
    Q_UNUSED(manual);
    if (m_updateCheckRunning) return;
    if (!m_updateNet) m_updateNet = new QNetworkAccessManager(this);
    m_updateCheckRunning = true;
    if (m_toolbar) m_toolbar->setUpdaterStatus(QStringLiteral("正在检查更新…"));
    QNetworkRequest req(QUrl(QStringLiteral(
        "https://api.github.com/repos/WGR-CN/WGR-ScreenInk/releases/latest")));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("LumaInk-Updater"));
    req.setTransferTimeout(8000);
    QNetworkReply *reply = m_updateNet->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        onUpdateReply(reply);
    });
}

void MainWindow::onUpdateReply(QNetworkReply *reply) {
    m_updateCheckRunning = false;
    const int httpStatus =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    const QNetworkReply::NetworkError netErr = reply->error();
    reply->deleteLater();
    if (!m_toolbar) return;
    if (!m_autoCheckUpdate) {
        m_toolbar->setUpdaterStatus(QStringLiteral("已关闭自动检查"));
        return;
    }
    if (netErr != QNetworkReply::NoError || httpStatus < 200 || httpStatus >= 300) {
        m_toolbar->setUpdaterStatus(QStringLiteral("检查失败，可稍后重试"));
        return;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        m_toolbar->setUpdaterStatus(QStringLiteral("检查失败（响应异常）"));
        return;
    }
    const QString tag = doc.object().value(QStringLiteral("tag_name")).toString().trimmed();
    if (tag.isEmpty()) {
        m_toolbar->setUpdaterStatus(QStringLiteral("未找到可用发行版"));
        return;
    }
    const QVersionNumber remote = parseVersionTag(tag);
    const QVersionNumber current = parseVersionTag(QStringLiteral("v1.3"));
    if (!remote.isNull() && remote > current)
        m_toolbar->setUpdaterStatus(QStringLiteral("发现新版本 ") + tag);
    else
        m_toolbar->setUpdaterStatus(QStringLiteral("已是最新版本"));
}

bool MainWindow::systemThemeIsDark() const {
    // 隔离测试钩子（仅当 exe 目录存在 WGR_DEBUG 标记时生效）：
    // 通过 runtime/WGR_TEST_SYSTEM_THEME 文件注入系统主题（dark/light），
    // 避免在隐藏桌面测试中修改 HKCU 影响主桌面或生产环境。
    if (QFile::exists(QDir(QCoreApplication::applicationDirPath()).filePath("WGR_DEBUG"))) {
        QFile tf(QDir(QCoreApplication::applicationDirPath()).filePath("WGR_TEST_SYSTEM_THEME"));
        if (tf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString v = QString::fromLatin1(tf.readAll()).trimmed().toLower();
            if (v == QLatin1String("dark") || v == QLatin1String("true") || v == QLatin1String("0"))
                return true;
            if (v == QLatin1String("light") || v == QLatin1String("false") || v == QLatin1String("1"))
                return false;
        }
    }
#ifdef Q_OS_WIN
    QSettings ps(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
                 QSettings::NativeFormat);
    return ps.value(QStringLiteral("AppsUseLightTheme"), 1).toInt() == 0;
#else
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#endif
}

void MainWindow::applyTheme(bool dark, bool persist) {
    m_darkTheme = dark;
    if (persist) {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue(QStringLiteral("ui/theme"), dark ? QStringLiteral("dark") : QStringLiteral("light"));
    }
    if (m_toolbar) m_toolbar->setDarkTheme(dark);
#ifdef WGR_QML_UI
    if (m_majorUpdateDialog) m_majorUpdateDialog->setDarkTheme(dark);
#endif
}

void MainWindow::setFollowSystemTheme(bool enabled) {
    m_followSystemTheme = enabled;
    {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue(QStringLiteral("ui/followSystemTheme"), enabled);
    }
    if (m_toolbar) m_toolbar->setFollowSystemTheme(enabled);
    if (enabled) {
        const bool dark = systemThemeIsDark();
        m_lastObservedSystemDark = dark;
        m_systemThemeSeen = true;
        applyTheme(dark, true);
        debugLogMain(QStringLiteral("theme: follow system enabled -> %1")
                         .arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
        if (m_systemThemeTimer) m_systemThemeTimer->start();
    } else {
        if (m_systemThemeTimer) m_systemThemeTimer->stop();
        debugLogMain(QStringLiteral("theme: follow system disabled (manual)"));
    }
}

void MainWindow::refreshSystemTheme() {
    if (!m_followSystemTheme) return;
    const bool dark = systemThemeIsDark();
    if (!m_systemThemeSeen || dark != m_lastObservedSystemDark) {
        m_systemThemeSeen = true;
        m_lastObservedSystemDark = dark;
        if (dark != m_darkTheme) {
            debugLogMain(QStringLiteral("theme: system changed -> %1")
                             .arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
            applyTheme(dark, true);
        }
    }
}

bool MainWindow::start() {
    // 1) 使用前必须弹出使用须知；不同意则退出进程。
    //    同意一次后记录在 exe 同目录 settings.ini（eula/accepted=true），
    //    之后启动不再弹窗，避免授课时段重复打扰。
    QSettings eulaSettings(settingsPath(), QSettings::IniFormat);
    if (!eulaSettings.value("eula/accepted", false).toBool()) {
        EulaDialog eula;
        eula.setWindowIcon(QApplication::windowIcon());
        if (eula.exec() != QDialog::Accepted) return false;
        eulaSettings.setValue("eula/accepted", true);
    }

    // 2) 创建批注层与工具栏（M3：经 ToolbarShell 按 ui/mode 选择 classic/modern，
    //    默认 classic = 旧 UI，即回退路径；modern 未编译时自动回退 classic）
    m_overlay = new Overlay;
    const QString uiMode = QSettings(settingsPath(), QSettings::IniFormat)
                               .value("ui/mode", "classic").toString();
    m_toolbar = ToolbarShell::create(uiMode, this);

    QSettings s(settingsPath(), QSettings::IniFormat);
    const QColor color = QColor(s.value("pen/color", "#FF3B30").toString());
    const qreal width = s.value("pen/width", 4.0).toDouble();
    // LumaInk v1.3：深浅主题跟随系统默认开启；关闭后才使用持久化的手动 ui/theme。
    m_followSystemTheme = s.value(QStringLiteral("ui/followSystemTheme"), true).toBool();
    const bool darkTheme = m_followSystemTheme
                               ? systemThemeIsDark()
                               : (s.value(QStringLiteral("ui/theme"), QStringLiteral("dark")).toString()
                                  != QLatin1String("light"));
    m_darkTheme = darkTheme;
    m_lastObservedSystemDark = darkTheme;
    m_systemThemeSeen = true;
    m_overlay->setColor(color);
    m_overlay->setPenWidth(width);
    m_toolbar->setColor(color);
    m_toolbar->setWidth(width);
    m_toolbar->setFollowSystemTheme(m_followSystemTheme);
    m_toolbar->setDarkTheme(darkTheme);
    if (m_followSystemTheme) {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue(QStringLiteral("ui/theme"), darkTheme ? QStringLiteral("dark") : QStringLiteral("light"));
    }
    // UI-4：modern 实时 GPU 液态玻璃（settings.ini ui/glass=auto|on|off，默认 auto；
    // 环境变量 WGR_GLASS 可在隔离测试中覆盖；GPU 不可用时 QmlToolbar 自动回退伪玻璃）
    m_toolbar->setGlassMode(s.value("ui/glass", "auto").toString());
    const bool startupCollapsed = s.value("ui/startCollapsed", true).toBool();
    m_slideshowAuto = s.value("ui/slideshowAuto", true).toBool();
    const int lastTool = s.value("ui/lastTool", static_cast<int>(Tool::Pen)).toInt();
    // Settings-2：默认批注工具优先于旧 ui/lastTool；未配置 ui/defaultTool 时保持 UI-3 原语义
    int defaultToolVal = s.contains("ui/defaultTool")
                             ? s.value("ui/defaultTool", static_cast<int>(Tool::Pen)).toInt()
                             : lastTool;
    if (defaultToolVal != static_cast<int>(Tool::Pen)
        && defaultToolVal != static_cast<int>(Tool::Highlighter)
        && defaultToolVal != static_cast<int>(Tool::Eraser))
        defaultToolVal = static_cast<int>(Tool::Pen);
    m_lastDrawTool = static_cast<Tool>(defaultToolVal);
    m_toolbar->setStartupCollapsed(startupCollapsed);
    m_toolbar->setSlideshowAuto(m_slideshowAuto);
    m_toolbar->setDefaultTool(defaultToolVal);
    m_autoCheckUpdate = s.value("ui/autoCheckUpdate", true).toBool();
    m_toolbar->setAutoCheckUpdate(m_autoCheckUpdate);
    if (m_autoCheckUpdate)
        m_toolbar->setUpdaterStatus(isSelfTestRun() ? QStringLiteral("尚未检查")
                                                   : QStringLiteral("正在检查更新…"));
    else
        m_toolbar->setUpdaterStatus(QStringLiteral("已关闭自动检查"));

    // 3) 工具栏 -> 批注层（信号全部经 ToolbarShell 转发，classic/modern 同一套连接）
    connect(m_toolbar, &ToolbarShell::toolSelected, this, &MainWindow::onToolSelected);
    connect(m_toolbar, &ToolbarShell::colorSelected, this, [this](const QColor &c) {
        m_overlay->setColor(c);
        m_toolbar->setColor(c);
        refocusOverlay();
    });
    connect(m_toolbar, &ToolbarShell::widthSelected, this, [this](qreal w) {
        m_overlay->setPenWidth(w);
        m_toolbar->setWidth(w);
        refocusOverlay();
    });
    connect(m_toolbar, &ToolbarShell::undoRequested, this, [this] {
        m_overlay->undo();
        refocusOverlay();
    });
    connect(m_toolbar, &ToolbarShell::redoRequested, this, [this] {
        m_overlay->redo();
        refocusOverlay();
    });
    connect(m_toolbar, &ToolbarShell::clearRequested, this, [this] {
        m_overlay->clear();
        refocusOverlay();
    });
    connect(m_toolbar, &ToolbarShell::quitRequested, this, &MainWindow::onQuit);
    connect(m_toolbar, &ToolbarShell::exitSlideshowRequested, this, &MainWindow::exitSlideshow);
    // LumaInk v1.3：主题请求统一由宿主校验、落盘并回写桥。
    // 手动切换深浅主题会自动关闭“跟随系统”；开启跟随后立即读取系统主题并实时监听。
    connect(m_toolbar, &ToolbarShell::themeRequested, this, [this](bool dark) {
        if (m_followSystemTheme) {
            m_followSystemTheme = false;
            {
                QSettings st(settingsPath(), QSettings::IniFormat);
                st.setValue(QStringLiteral("ui/followSystemTheme"), false);
            }
            if (m_toolbar) m_toolbar->setFollowSystemTheme(false);
            if (m_systemThemeTimer) m_systemThemeTimer->stop();
        }
        applyTheme(dark, true);
        debugLogMain(QStringLiteral("theme: manual request -> %1 (follow off)")
                         .arg(dark ? QStringLiteral("dark") : QStringLiteral("light")));
    });
    connect(m_toolbar, &ToolbarShell::followSystemThemeRequested, this, [this](bool enabled) {
        setFollowSystemTheme(enabled);
    });
    // ---- Settings-2：设置中心请求：校验 → 写 settings.ini → 应用 → 回写桥 ----
    connect(m_toolbar, &ToolbarShell::glassModeRequested, this, [this](const QString &mode) {
        QString m = mode.trimmed().toLower();
        if (m != QLatin1String("auto") && m != QLatin1String("on") && m != QLatin1String("off"))
            return;
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("ui/glass", m);
        if (m_toolbar) m_toolbar->setGlassMode(m);
    });
    connect(m_toolbar, &ToolbarShell::startupCollapsedRequested, this, [this](bool collapsed) {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("ui/startCollapsed", collapsed);
        if (m_toolbar) m_toolbar->setStartupCollapsed(collapsed);
    });
    connect(m_toolbar, &ToolbarShell::slideshowAutoRequested, this, [this](bool enabled) {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("ui/slideshowAuto", enabled);
        m_slideshowAuto = enabled;
        m_debounceCount = 0;
        m_debounceDetect = m_slideshow;
        if (m_poller) m_poller->active.store(m_slideshow);
        if (m_toolbar) m_toolbar->setSlideshowAuto(enabled);
    });
    connect(m_toolbar, &ToolbarShell::defaultToolRequested, this, [this](int tool) {
        if (tool != static_cast<int>(Tool::Pen)
            && tool != static_cast<int>(Tool::Highlighter)
            && tool != static_cast<int>(Tool::Eraser))
            return;
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("ui/defaultTool", tool);
        m_lastDrawTool = static_cast<Tool>(tool);
        if (m_toolbar) m_toolbar->setDefaultTool(tool);
    });
    connect(m_toolbar, &ToolbarShell::settingsColorRequested, this, [this](const QColor &c) {
        if (!c.isValid()) return;
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("pen/color", c.name());
        if (m_overlay) m_overlay->setColor(c);
        if (m_toolbar) m_toolbar->setColor(c);
    });
    connect(m_toolbar, &ToolbarShell::settingsWidthRequested, this, [this](qreal w) {
        if (!qIsFinite(w)) return;
        w = qBound(1.0, w, 60.0);
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("pen/width", w);
        if (m_overlay) m_overlay->setPenWidth(w);
        if (m_toolbar) m_toolbar->setWidth(w);
    });
    connect(m_toolbar, &ToolbarShell::resetPenDefaultsRequested, this, [this] {
        const QColor defColor(QStringLiteral("#FF3B30"));
        const qreal defWidth = 4.0;
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("pen/color", defColor.name());
        st.setValue("pen/width", defWidth);
        if (m_overlay) { m_overlay->setColor(defColor); m_overlay->setPenWidth(defWidth); }
        if (m_toolbar) { m_toolbar->setColor(defColor); m_toolbar->setWidth(defWidth); }
    });
    connect(m_toolbar, &ToolbarShell::resetSettingsRequested, this, &MainWindow::applyDefaultSettings);
    connect(m_toolbar, &ToolbarShell::autoCheckUpdateRequested, this, [this](bool enabled) {
        m_autoCheckUpdate = enabled;
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue("ui/autoCheckUpdate", enabled);
        if (m_toolbar) m_toolbar->setAutoCheckUpdate(enabled);
        if (!enabled) {
            if (m_toolbar) m_toolbar->setUpdaterStatus(QStringLiteral("已关闭自动检查"));
            return;
        }
        if (isSelfTestRun()) {
            if (m_toolbar) m_toolbar->setUpdaterStatus(QStringLiteral("尚未检查"));
        } else {
            checkForUpdates(true);
        }
    });
    connect(m_toolbar, &ToolbarShell::checkUpdateRequested, this, [this] {
        checkForUpdates(true);
    });

    // 4) 批注层 -> 工具栏
    connect(m_overlay, &Overlay::changed, this, &MainWindow::onStateChanged);
    connect(m_overlay, &Overlay::toolRequested, this, &MainWindow::applyTool);
    connect(m_overlay, &Overlay::toggleRequested, this, &MainWindow::onToggleAnnotation);
    connect(m_overlay, &Overlay::pageFlipRequested, this, &MainWindow::flipSlide);
    connect(m_toolbar, &ToolbarShell::pageFlipRequested, this, &MainWindow::flipSlide);

    // 5) 托盘图标
    m_tray = new QSystemTrayIcon(QApplication::windowIcon(), this);
    m_tray->setToolTip("LumaInk 批注 - Ctrl+Alt+D 切换批注");
    m_trayMenu = new QMenu;
    QAction *actToggle = m_trayMenu->addAction("开始 / 停止批注  (Ctrl+Alt+D)");
    connect(actToggle, &QAction::triggered, this, &MainWindow::onToggleAnnotation);
    QAction *actBar = m_trayMenu->addAction("收起 / 展开工具栏");
    connect(actBar, &QAction::triggered, this, [this] {
        if (!m_toolbar) return;
        if (m_toolbar->isShown()) m_toolbar->collapse();
        else m_toolbar->expand();
    });
    if (m_toolbar->isModern()) {
        QAction *actSettings = m_trayMenu->addAction("设置");
        connect(actSettings, &QAction::triggered, this, [this] {
            if (m_toolbar) m_toolbar->openSettings();
        });
    }
    QAction *actAuto = m_trayMenu->addAction("开机自启");
    actAuto->setCheckable(true);
    m_autostartAction = actAuto;
    const bool autoOn = QSettings(settingsPath(), QSettings::IniFormat)
                            .value("ui/autostart", true).toBool();
    actAuto->setChecked(autoOn);
    setAutostart(autoOn);  // 每次启动同步 Run 键，exe 路径变化也能自愈
    connect(actAuto, &QAction::toggled, this, [this](bool on) {
        setAutostart(on);
        if (m_toolbar) m_toolbar->setAutostart(on);
    });
    connect(m_toolbar, &ToolbarShell::autostartToggleRequested, this, [this] {
        // QML 菜单/设置中心切换开机自启：读写 settings.ini 并同步 Run 键，
        // 同时回写托盘菜单勾选状态，避免两个入口状态分叉。
        QSettings st(settingsPath(), QSettings::IniFormat);
        const bool on = !st.value("ui/autostart", true).toBool();
        setAutostart(on);
        m_toolbar->setAutostart(on);
        if (m_autostartAction) {
            QSignalBlocker blocker(m_autostartAction);
            m_autostartAction->setChecked(on);
        }
    });
    m_toolbar->setAutostart(autoOn);
    m_trayMenu->addSeparator();
    QAction *actEula = m_trayMenu->addAction("查看使用须知");
    connect(actEula, &QAction::triggered, this, [] {
        EulaDialog dlg;
        dlg.setWindowTitle("使用须知（关于）- LumaInk");
        dlg.exec();
    });
    QAction *actRestart = m_trayMenu->addAction("重启 LumaInk");
    m_trayRestartAction = actRestart;
    connect(actRestart, &QAction::triggered, this, &MainWindow::onTrayRestart);
    QAction *actQuit = m_trayMenu->addAction("退出 LumaInk");
    m_trayQuitAction = actQuit;
    connect(actQuit, &QAction::triggered, this, &MainWindow::onTrayQuit);
    m_tray->setContextMenu(m_trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) onToggleAnnotation();
    });

    // 7) Office 放映适配：每 500ms 检测 PowerPoint 放映窗口，
    //    放映时工具栏自动贴屏幕最下方居中，结束放映后自动滑回任务栏上方并收起
    m_officeTimer = new QTimer(this);
    connect(m_officeTimer, &QTimer::timeout, this, &MainWindow::checkSlideshow);
    m_officeTimer->start(500);
    checkSlideshow();

    // 跟随系统主题：轻量轮询 Windows AppsUseLightTheme；隔离测试模式下 150ms 以便快速验证。
    m_systemThemeTimer = new QTimer(this);
    const bool debugThemeHook = QFile::exists(QDir(QCoreApplication::applicationDirPath())
                                                  .filePath(QStringLiteral("WGR_DEBUG")));
    m_systemThemeTimer->setInterval(debugThemeHook ? 150 : 800);
    connect(m_systemThemeTimer, &QTimer::timeout, this, &MainWindow::refreshSystemTheme);
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
            [this](Qt::ColorScheme) { if (m_followSystemTheme) refreshSystemTheme(); });
    if (m_followSystemTheme) m_systemThemeTimer->start();

    // 放映页码后台轮询线程：每 500ms 从 PowerPoint COM 取页码，翻页条显示 当前页/总页数
    // COM 调用在独立线程执行，PowerPoint 忙碌时也不会卡死批注层/工具栏
    m_poller = new SlidePoller(this);
    m_poller->start(QThread::LowPriority);

    // 6) 初始为鼠标模式（批注层穿透）；工具栏启动即贴边收起，两侧箭头可展开
    m_overlay->show();
    applyTool(Tool::Cursor);
    m_toolbar->placeBottomCenter();
    // Settings-2：启动行为可配置；默认仍为贴边收起（与 UI-3 / 生产一致）
    if (startupCollapsed) m_toolbar->showCollapsed();
    else m_toolbar->showAnimated();
    m_tray->show();
    // UI-5 发行版：默认启动后自动检查一次最新发行版（隔离自测不联网）
    if (m_autoCheckUpdate && !isSelfTestRun()) {
        QTimer::singleShot(1200, this, [this] {
            if (m_autoCheckUpdate) checkForUpdates(false);
        });
    }
#ifdef WGR_QML_UI
    // UI-5 重大更新弹窗：首次打开发行版时弹出；用户选择“不再提示”后持久跳过。
    // 隔离自测不弹出，避免遮挡测试窗口。
    if (!isSelfTestRun()) {
        QTimer::singleShot(450, this, [this] { showMajorUpdateIfNeeded(); });
    }
#endif

    // 守护进程：正常启动完成（EULA 已接受）后拉起 WGRGuard.exe；仅托盘退出允许其停止。
    startGuard();

#ifdef Q_OS_WIN
    // 集成测试钩子（仅 exe 目录存在 WGR_DEBUG 时生效）：定时触发真实的托盘退出/重启 QAction，
    // 用于验证守护正常退出与受控重启路径。
    if (QFile::exists(QDir(QCoreApplication::applicationDirPath()).filePath("WGR_DEBUG"))) {
        bool ok = false;
        const int trayExitMs = qEnvironmentVariableIntValue("WGR_TEST_TRAY_EXIT_MS", &ok);
        if (ok && trayExitMs > 0 && m_trayQuitAction) {
            debugLogMain(QStringLiteral("test hook: tray exit in %1 ms").arg(trayExitMs));
            QTimer::singleShot(trayExitMs, this, [this] {
                if (m_trayQuitAction) m_trayQuitAction->trigger();
            });
        }
        bool restartOk = false;
        const int trayRestartMs = qEnvironmentVariableIntValue("WGR_TEST_TRAY_RESTART_MS", &restartOk);
        if (restartOk && trayRestartMs > 0 && m_trayRestartAction) {
            debugLogMain(QStringLiteral("test hook: tray restart in %1 ms").arg(trayRestartMs));
            QTimer::singleShot(trayRestartMs, this, [this] {
                if (m_trayRestartAction) m_trayRestartAction->trigger();
            });
        }
    }
#endif
    return true;
}

void MainWindow::showMajorUpdateIfNeeded() {
#ifdef WGR_QML_UI
    // 守护自动重启属于后台恢复，不重复打扰用户（不弹“重大更新”弹窗）
    if (QCoreApplication::arguments().contains(QStringLiteral("--guard-restart")))
        return;
    QSettings s(settingsPath(), QSettings::IniFormat);
    // v1.3：按版本记录“不再提示”，即使旧版本曾勾过不再提示，本次重大更新仍显示一次。
    if (s.value(QStringLiteral("ui/majorUpdateDismissedVersion")).toString()
        == QLatin1String("1.3"))
        return;
    if (m_majorUpdateDialog) {
        m_majorUpdateDialog->show();
        m_majorUpdateDialog->raise();
        m_majorUpdateDialog->activateWindow();
        return;
    }
    const bool dark = m_darkTheme;
    m_majorUpdateDialog = new MajorUpdateDialog(dark);
    connect(m_majorUpdateDialog, &MajorUpdateDialog::ignoreRequested, this, [this] {
        // 忽略本次：不写任何配置，下次启动仍会弹出
        if (m_majorUpdateDialog) {
            m_majorUpdateDialog->hide();
            m_majorUpdateDialog->deleteLater();
            m_majorUpdateDialog = nullptr;
        }
    });
    connect(m_majorUpdateDialog, &MajorUpdateDialog::neverRemindRequested, this, [this] {
        // 不再提示：持久化到 settings.ini，后续启动跳过弹窗
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue(QStringLiteral("ui/majorUpdateDismissedVersion"), QStringLiteral("1.3"));
        st.sync();
        if (m_majorUpdateDialog) {
            m_majorUpdateDialog->hide();
            m_majorUpdateDialog->deleteLater();
            m_majorUpdateDialog = nullptr;
        }
    });
    m_majorUpdateDialog->show();
    m_majorUpdateDialog->raise();
    m_majorUpdateDialog->activateWindow();
#endif
}

void MainWindow::applyDefaultSettings() {
    const QColor defColor(QStringLiteral("#FF3B30"));
    const qreal defWidth = 4.0;
    const bool sysDark = systemThemeIsDark();
    {
        QSettings s(settingsPath(), QSettings::IniFormat);
        s.setValue("pen/color", defColor.name());
        s.setValue("pen/width", defWidth);
        s.setValue("ui/followSystemTheme", true);
        s.setValue("ui/theme", sysDark ? QStringLiteral("dark") : QStringLiteral("light"));
        s.setValue("ui/glass", QStringLiteral("auto"));
        s.setValue("ui/startCollapsed", true);
        s.setValue("ui/slideshowAuto", true);
        s.setValue("ui/defaultTool", static_cast<int>(Tool::Pen));
        s.setValue("ui/lastTool", static_cast<int>(Tool::Pen));
        s.setValue("ui/autoCheckUpdate", true);
    }
    m_followSystemTheme = true;
    m_lastObservedSystemDark = sysDark;
    m_systemThemeSeen = true;
    m_lastDrawTool = Tool::Pen;
    m_autoCheckUpdate = true;
    m_slideshowAuto = true;
    m_debounceCount = 0;
    m_debounceDetect = m_slideshow;
    if (m_poller) m_poller->active.store(m_slideshow);
    if (m_overlay) {
        m_overlay->setColor(defColor);
        m_overlay->setPenWidth(defWidth);
    }
    if (m_toolbar) {
        m_toolbar->setColor(defColor);
        m_toolbar->setWidth(defWidth);
        m_toolbar->setDefaultTool(static_cast<int>(Tool::Pen));
        m_toolbar->setStartupCollapsed(true);
        m_toolbar->setSlideshowAuto(true);
        m_toolbar->setFollowSystemTheme(true);
        m_toolbar->setDarkTheme(sysDark);
        m_toolbar->setGlassMode(QStringLiteral("auto"));
        m_toolbar->setAutoCheckUpdate(true);
        if (isSelfTestRun()) {
            m_toolbar->setUpdaterStatus(QStringLiteral("尚未检查"));
        } else {
            m_toolbar->setUpdaterStatus(QStringLiteral("正在检查更新…"));
            QTimer::singleShot(0, this, [this] {
                if (m_autoCheckUpdate) checkForUpdates(false);
            });
        }
    }
    m_darkTheme = sysDark;
#ifdef WGR_QML_UI
    if (m_majorUpdateDialog) m_majorUpdateDialog->setDarkTheme(sysDark);
#endif
    if (m_followSystemTheme && m_systemThemeTimer) m_systemThemeTimer->start();
}

void MainWindow::setAutostart(bool on) {
    QSettings s(settingsPath(), QSettings::IniFormat);
    // 候选/隔离运行保护：settings.ini 里 ui/manageAutostart=false 时仅保存本地状态，
    // 不写 HKCU Run（避免现代 UI 发行版覆盖或删除生产 classic 的开机自启项）。
    if (s.value("ui/manageAutostart", true).toBool()) {
#ifdef Q_OS_WIN
        // 开机自启：写入 HKCU Run 键（仅一个字符串值，不占磁盘空间）
        QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      QSettings::NativeFormat);
        if (on) {
            run.setValue("LumaInk", QString("\"%1\"").arg(
                             QDir::toNativeSeparators(QCoreApplication::applicationFilePath())));
            run.remove("WGR"); // 旧品牌自启项迁移清理
        } else {
            run.remove("LumaInk");
            run.remove("WGR");
        }
#endif
    }
    s.setValue("ui/autostart", on);
}

void MainWindow::refocusOverlay() {
    if (m_overlay && m_overlay->isAnnotating()) {
        pinZOrder();
        m_overlay->setFocus();
    }
}

// 统一的置顶顺序：批注层压在 TOPMOST 组最底，工具栏 > 边缘箭头 > 翻页条依次在上，
// 任何时刻都不会出现"翻页条把批注栏压下去"或反之的相互遮挡
void MainWindow::pinZOrder(bool force) {
#ifdef Q_OS_WIN
    // 低端设备优化：非放映态下 500ms 看门狗的置顶重申降频为每 4 拍一次（约 2s）。
    // 每次重申包含 overlay + toolbar + 两侧箭头 + 两侧翻页条的多条 SetWindowPos
    // 以及玻璃窗口 reassertFollow/alignToTargetNow 强制重对齐，普通书写模式下
    // 每 500ms 无条件重排顶层窗口是周期性微卡顿来源；放映态（与 TOPMOST 放映窗口
    // 竞争）保持 500ms 节奏；用户操作触发的强制调用（force=true）不受限。
    if (!force && !m_slideshow && (++m_pinTick % 4) != 1)
        return;
    if (m_overlay) {
        SetWindowPos(reinterpret_cast<HWND>(m_overlay->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (m_toolbar) m_toolbar->enforceTopmost();  // toolbar -> 两侧箭头 -> 两侧翻页条
#endif
}

void MainWindow::raiseTopmost(QWidget *w) {
    if (!w) return;
    w->raise();
    w->activateWindow();
#ifdef Q_OS_WIN
    SetWindowPos(reinterpret_cast<HWND>(w->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
}

#ifdef Q_OS_WIN
// 注入按键前把键盘焦点交还放映窗口。画笔落在批注层后批注层会成为前台窗口
// （批注层的 Esc/Ctrl+Z 快捷键依赖焦点，故不加 NOACTIVATE），此时 keybd_event
// 注入的翻页/退出按键会全部落进批注层而不是 PowerPoint（23:49 实测翻页失效的根因）。
// 我们是前台进程，允许直接把前台移交给放映窗口；前台是其他应用时不越权抢夺
static void forceForeground(HWND hwnd) {
    if (!hwnd) return;
    if (GetForegroundWindow() == hwnd) return;
    DWORD fgPid = 0;
    const DWORD fgThread = GetWindowThreadProcessId(GetForegroundWindow(), &fgPid);
    if (GetForegroundWindow() && fgPid != GetCurrentProcessId()) {
        debugLogMain("forceForeground: foreground belongs to another app, skip");
        return;
    }
    AttachThreadInput(GetCurrentThreadId(), fgThread, TRUE);
    SetForegroundWindow(hwnd);
    AttachThreadInput(GetCurrentThreadId(), fgThread, FALSE);
    if (GetForegroundWindow() != hwnd)
        debugLogMain("forceForeground: SetForegroundWindow failed");
}
#endif

void MainWindow::checkSlideshow() {
#ifdef Q_OS_WIN
    // Settings-2：关闭“放映自动联动”后不再自动进入/退出放映模式；
    // 若当前已经在放映模式中，保持手动“退出放映”可用（页码轮询按当前状态维持）。
    if (!m_slideshowAuto) {
        if (m_poller) m_poller->active.store(m_slideshow);
        pinZOrder(false);
        return;
    }
    m_showHwnd = findSlideshowWindow();
    bool present = m_showHwnd != 0;
    // COM 准绳：放映中 PowerPoint 失焦瞬间可能隐藏 screen class 窗口导致枚举漏检，
    // 漏检若按"放映结束"处理会清空墨迹桶并收起批注栏（墨迹丢失事故）。
    // 只要 2 秒内 COM 还成功读到过页码，就认定放映仍在
    if (!present && m_slideshow && m_lastSlideInfoMs > 0
        && QDateTime::currentMSecsSinceEpoch() - m_lastSlideInfoMs < 2000)
        present = true;
    // 防抖：检测结果需连续 2 个周期（约 2 秒）一致才切换放映模式。
    // 真机 PowerPoint 退出时窗口关闭有延迟、开启瞬间可能有闪烁，
    // 不加防抖会导致翻页条/批注栏随检测来回闪现，甚至卡在"翻页条挂着但工具栏收起"的死状态
    if (present != m_slideshow) {
        if (present != m_debounceDetect) {
            m_debounceDetect = present;
            m_debounceCount = 1;
            pinZOrder(false);
            return;
        }
        if (++m_debounceCount < 2) {
            pinZOrder(false);
            return;
        }
        m_debounceCount = 0;
        m_debounceDetect = present;
        m_slideshow = present;
        if (m_toolbar) m_toolbar->setSlideshowMode(present);
        if (m_overlay) {
            // 放映开始：清空历史墨迹，按页重新记录；放映结束：全部淡出清空并切回鼠标
            if (present) m_overlay->resetInk();
            else {
                m_overlay->fadeOutAll();
                applyTool(Tool::Cursor);
            }
        }
    } else {
        m_debounceCount = 0;
        m_debounceDetect = present;
    }
    // 页码轮询只在放映期间激活（后台线程，COM 不占 GUI）
    if (m_poller) m_poller->active.store(present);
    // 置顶看门狗：放映窗口等 TOPMOST 窗口创建得更晚会盖住批注层/工具栏，
    // 每 500ms 按固定次序重申置顶，保证批注层、工具栏、翻页条同时可见可用
    pinZOrder(false);
#endif
}

quintptr MainWindow::findSlideshowWindow() {
#ifdef Q_OS_WIN
    HWND found = nullptr;
    EnumWindows(enumSlideshowProc, reinterpret_cast<LPARAM>(&found));
    return reinterpret_cast<quintptr>(found);
#else
    return 0;
#endif
}

void MainWindow::onSlideInfo(int cur, int total, bool fake) {
    // 只有真实 COM 读数才能刷新放映检测准绳；假页码（模拟器钩子）不许毒化检测
    if (!fake) m_lastSlideInfoMs = QDateTime::currentMSecsSinceEpoch();
    if (!m_slideshow || !m_toolbar) return;
    m_toolbar->setPageInfo(cur, total);
    // 按页墨迹：页码变化时切换墨迹桶（旧页墨迹入库，新页墨迹重现）
    if (m_overlay) m_overlay->setSlideIndex(cur);
    debugLogMain(QString("slide info: %1/%2").arg(cur).arg(total));
}

void MainWindow::exitSlideshow() {
#ifdef Q_OS_WIN
    if (m_ui3BlockOsInput) {
        ++m_ui3ExitCount;
        debugLogMain("exitSlideshow: UI3 selftest suppressed OS ESC injection");
    } else {
        // 真机 PowerPoint 不处理 PostMessage 投递的 Esc（实测没退出去）：改用真实按键注入。
        // 同 flipSlide：批注层持有焦点时 Esc 会落进批注层，注入前先把前台交还放映窗口
        forceForeground(reinterpret_cast<HWND>(findSlideshowWindow()));
        keybd_event(VK_ESCAPE, 0, 0, 0);
        keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
        debugLogMain("exitSlideshow: sent ESC");
        // 兜底：600/1400ms 后若放映窗口仍在则补发真实 Esc（防抖期间模式不会来回横跳）
        for (int i = 1; i <= 2; ++i) {
            QTimer::singleShot(i == 1 ? 600 : 1400, this, [this] {
                if (m_ui3BlockOsInput) return;
                if (m_slideshow) return;                 // 已重新进入放映模式则不再补发
                if (findSlideshowWindow() == 0) return;  // 放映窗口已关闭
                forceForeground(reinterpret_cast<HWND>(findSlideshowWindow()));
                keybd_event(VK_ESCAPE, 0, 0, 0);
                keybd_event(VK_ESCAPE, 0, KEYEVENTF_KEYUP, 0);
                debugLogMain("exitSlideshow: retry ESC");
            });
        }
    }
#endif
    m_showHwnd = 0;
    m_slideshow = false;
    m_debounceCount = 0;
    m_debounceDetect = false;
    if (m_toolbar) m_toolbar->setSlideshowMode(false);
    // 退出放映收尾：全部墨迹淡出清空 + 自动切回鼠标模式；批注栏由 setSlideshowMode(false) 收起
    if (m_overlay) m_overlay->fadeOutAll();
    applyTool(Tool::Cursor);
}

void MainWindow::flipSlide(int delta) {
#ifdef Q_OS_WIN
    if (m_ui3BlockOsInput) {
        m_ui3LastFlip = delta;
        ++m_ui3FlipCount;
        debugLogMain(QString("flipSlide(%1): UI3 selftest suppressed OS key injection").arg(delta));
        return;
    }
    // 真机 PowerPoint 不处理 PostMessage 投递的按键（模拟器收、真机直接丢弃）：
    // 改用全局真实按键注入。注入前必须把焦点交还放映窗口——画笔落在批注层后
    // 批注层是前台窗口，不交还的话按键会落进批注层，翻页条就"点了没反应"
    forceForeground(reinterpret_cast<HWND>(m_showHwnd ? m_showHwnd : findSlideshowWindow()));
    const WORD vk = delta > 0 ? VK_RIGHT : VK_LEFT;
    keybd_event(vk, 0, 0, 0);
    keybd_event(vk, 0, KEYEVENTF_KEYUP, 0);
    debugLogMain(QString("flipSlide(%1): sent key").arg(delta));
#endif
}

void MainWindow::applyTool(Tool t) {
    if (t != Tool::Cursor) m_lastDrawTool = t;
    m_overlay->setTool(t);
    m_toolbar->setActive(t);
    if (t != Tool::Cursor) {
        // 不用 Qt 的 raise()/activateWindow() 打乱窗口相对顺序：按固定次序重申置顶，
        // 保证批注层、工具栏、翻页条同时可用
        pinZOrder();
        m_overlay->setFocus();
    }
}

void MainWindow::onToolSelected(int tool) {
    applyTool(static_cast<Tool>(tool));
}

void MainWindow::onToggleAnnotation() {
    if (!m_overlay) return;
    applyTool(m_overlay->isAnnotating() ? Tool::Cursor : m_lastDrawTool);
}

void MainWindow::onStateChanged() {
    if (m_toolbar && m_overlay)
        m_toolbar->setUndoRedo(m_overlay->canUndo(), m_overlay->canRedo());
}

void MainWindow::onTrayQuit() {
#ifdef Q_OS_WIN
    // 只有托盘右键菜单“退出 LumaInk”会走这里：先通知守护正常退出，再执行原有退出保存
    signalGracefulExit();
#endif
    onQuit();
}

void MainWindow::onTrayRestart() {
    debugLogMain(QStringLiteral("tray restart requested"));
#ifdef Q_OS_WIN
    // 首选：守护存活时发送受控重启事件，守护保持同一进程并拉起新 LumaInk 实例。
    if (m_restartEvent && guardMutexExists()) {
        SetEvent(m_restartEvent);
        debugLogMain(QStringLiteral("guard: tray restart -> restart signal"));
        onQuit();
        return;
    }
    // 兜底：未安装/未启动守护时，由同程序 --restart-wait 帮手等待旧 PID 退出后拉起。
    const QString exe = QCoreApplication::applicationFilePath();
    const QString pid = QString::number(GetCurrentProcessId());
    qint64 helperPid = 0;
    const bool ok = QProcess::startDetached(exe, QStringList()
                                                  << QStringLiteral("--restart-wait") << pid,
                                            QCoreApplication::applicationDirPath(), &helperPid);
    debugLogMain(QStringLiteral("restart fallback helper ok=%1 helperPid=%2")
                     .arg(ok ? 1 : 0).arg(helperPid));
#endif
    onQuit();
}

void MainWindow::onQuit() {
    if (m_overlay) {
        QSettings s(settingsPath(), QSettings::IniFormat);
        s.setValue("pen/color", m_overlay->color().name());
        s.setValue("pen/width", m_overlay->penWidth());
        s.setValue("ui/lastTool", static_cast<int>(m_lastDrawTool));
    }
    qApp->quit();
}
