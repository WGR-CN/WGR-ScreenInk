// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "GlassBackdropWindow.h"

#include <QResizeEvent>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QCoreApplication>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QDebug>
#include <chrono>
#include <cstdio>

namespace {
constexpr int kFollowGap = 8;   // 玻璃贴在目标窗口下方的间距（物理像素）

// —— 时序诊断（生产排障）：玻璃初始化关键节点写 exe 目录 wgr-glass.log，
//    正常启动约 4 行，仅首帧/首事件记录，不产生持续 IO。用于定位
//    「showEvent 内嵌套启动导致 initializeGL 永不执行」一类时序问题。
QElapsedTimer g_diagT;
bool g_diagShowSeen = false;
bool g_diagUpdateSeen = false;

void diagLog(const QString &msg) {
    QFile f(QDir(QCoreApplication::applicationDirPath()).filePath("wgr-glass.log"));
    if (!f.open(QIODevice::Append | QIODevice::Text)) return;
    QTextStream(&f) << QDateTime::currentDateTime().toString("HH:mm:ss.zzz")
                    << "  [glass] " << msg << "\n";
}

// —— Win10 捕获排除适配 ——
// WDA_EXCLUDEFROMCAPTURE（0x11）自 Windows 10 Version 2004（build 19041）起才受支持；
// 在更早的 Win10 上设置该值的行为等同于 WDA_MONITOR，导致 DXGI Desktop Duplication
// 捕获到玻璃窗口所在矩形时变成黑块/异常。Windows 10 1709（build 16299）起提供
// WCA_EXCLUDED_FROM_DDA（24），可将窗口从 Desktop Duplication 中排除且不影响捕获内容。
constexpr DWORD kWcaExcludedFromDda = 24;

struct WgrWindowCompositionAttribData {
    DWORD attrib;
    PVOID pvData;
    SIZE_T cbData;
};
using WgrSetWindowCompositionAttributeFn =
    BOOL (WINAPI *)(HWND, WgrWindowCompositionAttribData *);

struct WgrOsVersionInfo {
    ULONG dwOSVersionInfoSize;
    ULONG dwMajorVersion;
    ULONG dwMinorVersion;
    ULONG dwBuildNumber;
    ULONG dwPlatformId;
    WCHAR szCSDVersion[128];
};

quint32 windowsBuildNumber() {
    static const quint32 build = []() -> quint32 {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (ntdll) {
            using RtlGetVersionFn = LONG (WINAPI *)(WgrOsVersionInfo *);
            auto fn = reinterpret_cast<RtlGetVersionFn>(
                reinterpret_cast<void *>(GetProcAddress(ntdll, "RtlGetVersion")));
            if (fn) {
                WgrOsVersionInfo vi{};
                vi.dwOSVersionInfoSize = sizeof(vi);
                if (fn(&vi) == 0)
                    return static_cast<quint32>(vi.dwBuildNumber);
            }
        }
        return 0;
    }();
    return build;
}

bool setExcludedFromDda(HWND hwnd, bool excluded, DWORD *lastError) {
    static WgrSetWindowCompositionAttributeFn fn = []() {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (!user32) return static_cast<WgrSetWindowCompositionAttributeFn>(nullptr);
        return reinterpret_cast<WgrSetWindowCompositionAttributeFn>(
            reinterpret_cast<void *>(GetProcAddress(user32, "SetWindowCompositionAttribute")));
    }();
    if (!fn) {
        if (lastError) *lastError = ERROR_CALL_NOT_IMPLEMENTED;
        return false;
    }
    BOOL value = excluded ? TRUE : FALSE;
    WgrWindowCompositionAttribData data{};
    data.attrib = kWcaExcludedFromDda;
    data.pvData = &value;
    data.cbData = sizeof(value);
    SetLastError(0);
    const BOOL ok = fn(hwnd, &data);
    if (lastError) *lastError = ok ? 0 : GetLastError();
    return ok != FALSE;
}
}

GlassBackdropWindow::GlassBackdropWindow(QWidget *parent)
    : QOpenGLWidget(parent) {
    // 注意：不用 Qt::WindowStaysOnBottomHint —— 实测会被全屏置顶应用（如班级中心）
    // 完全遮挡而不可见。Z 序策略：插入跟随目标窗口正下方（目标多为置顶层），
    // 无目标时兜底 HWND_TOPMOST，保证玻璃可见。
    setWindowFlags(Qt::FramelessWindowHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);   // 透明顶层：实际效果由测试程序实测验证
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(false);
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    setFormat(fmt);
    m_timer.setSingleShot(true);   // UI-4.1：单次定时器自调度，按帧预算稳定节拍
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &GlassBackdropWindow::sampleFrame);
}

GlassBackdropWindow::~GlassBackdropWindow() {
    stop();                   // 先停采样循环并回收工作线程
    releaseGlResources();     // GL 上下文此时仍 current（子类析构链内），显式回收
}

void GlassBackdropWindow::releaseGlResources() {
    if (!m_glOk)
        return;
    if (context()) {
        makeCurrent();
        m_renderer.release();
        doneCurrent();
    }
    m_glOk = false;
}

void GlassBackdropWindow::setGlassRegions(const QVector<GlassRegionLogical> &regions) {
    if (m_regions == regions && m_useRegions == !regions.isEmpty())
        return;   // 区域未变化：不产生无意义重绘
    m_regions = regions;
    m_useRegions = !regions.isEmpty();
    m_needsRender = true;
    if (isVisible())
        update();
}

void GlassBackdropWindow::clearGlassRegions() {
    if (m_regions.isEmpty() && !m_useRegions)
        return;
    m_regions.clear();
    m_useRegions = false;
    m_needsRender = true;
    if (isVisible())
        update();
}

void GlassBackdropWindow::setThemeDark(bool dark) {
    m_darkTheme = dark;
    m_cfg = dark ? GlassConfig::modernDark() : GlassConfig::modernLight();
    m_renderer.setConfig(m_cfg);
    m_needsRender = true;
    if (isVisible())
        update();
}

void GlassBackdropWindow::start(int fps) {
    g_diagT.restart();
    g_diagShowSeen = false;
    g_diagUpdateSeen = false;
    diagLog(QStringLiteral("start: fps=%1 geom=%2x%3@(%4,%5) visible=%6 opacity=%7 target=%8")
                .arg(fps > 0 ? fps : 30)
                .arg(width()).arg(height()).arg(x()).arg(y())
                .arg(isVisible())
                .arg(windowOpacity(), 0, 'f', 2)
                .arg(reinterpret_cast<quintptr>(m_hwndBelow), 0, 16));
    m_fps = fps > 0 ? fps : 30;
    m_running = true;
    m_hwndSelf.store(reinterpret_cast<HWND>(winId()));   // 强制创建原生窗口
    applyNativeFlags();
    setVisible(true);
    // Z 序：有跟随目标 → 插到目标正下方；无目标 → 置顶层兜底（保证可见）
    if (m_hwndBelow && IsWindow(m_hwndBelow)) {
        SetWindowPos(m_hwndSelf.load(), m_hwndBelow, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        SetWindowPos(m_hwndSelf.load(), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        m_topmostApplied = true;
    }
    clearFocus();
    m_lastStatsMs = 0;
    m_frameCount = 0;
    m_fpsShown = 0.0;
    m_needsRender = true;
    m_tickClock.restart();
    if (!m_timer.isActive())
        m_timer.start(0);
    // 工作线程：BitBlt 与 DWM 合成同步（实测 ~17-19ms），GUI 线程直采会拖垮帧率
    if (!m_capRun) {
        m_capRun = true;
        m_capThread = std::thread(&GlassBackdropWindow::captureLoop, this);
    }
}

void GlassBackdropWindow::stop() {
    m_running = false;
    m_timer.stop();
    if (m_capRun) {
        m_capRun = false;
        m_capCv.notify_all();
        if (m_capThread.joinable())
            m_capThread.join();
    }
    m_visibleCapture = false;
    setVisible(false);
}

void GlassBackdropWindow::setFollowTarget(HWND hwndBelow) {
    m_hwndBelow = hwndBelow;
    m_lastTargetValid = false;   // 下一帧强制重新断言位置与 Z 序
    m_topmostApplied = false;
}

void GlassBackdropWindow::setFollowMode(FollowMode mode) {
    m_followMode = mode;
    m_lastTargetValid = false;
    m_topmostApplied = false;
}

void GlassBackdropWindow::setFollowContentRect(const QRect &contentLogical) {
    if (contentLogical == m_followContent)
        return;
    m_followContent = contentLogical;
    m_lastTargetValid = false;   // 内容矩形变化 → 下一帧重新对齐
}

void GlassBackdropWindow::reassertFollow() {
    m_lastTargetValid = false;   // 强制下一帧重新断言位置与 Z 序
    m_zReassertCountdown = 0;
}

void GlassBackdropWindow::alignToTargetNow() {
    if (!m_hwndSelf || !IsWindow(m_hwndSelf))
        m_hwndSelf = isVisible() || testAttribute(Qt::WA_WState_Created)
                         ? reinterpret_cast<HWND>(winId()) : nullptr;
    syncFollowAndZOrder();
}

void GlassBackdropWindow::applyCaptureExclusion() {
    if (!m_hwndSelf || !IsWindow(m_hwndSelf))
        return;
    const HWND hwnd = m_hwndSelf.load();
    const quint32 build = windowsBuildNumber();
    // WDA_EXCLUDEFROMCAPTURE 自 Win10 2004 (19041) 才受支持；
    // 1709 (16299) 起用 WCA_EXCLUDED_FROM_DDA 从 DXGI Desktop Duplication 排除。
    const bool wdaExcludeSupported = build >= 19041;
    const bool wcaDdaSupported = build >= 16299;
    bool ok = false;
    DWORD gle = 0;
    QString policy;

    if (!m_captureExcluded) {
        SetWindowDisplayAffinity(hwnd, WDA_NONE);
        ok = true;
        if (wcaDdaSupported)
            ok = setExcludedFromDda(hwnd, false, &gle);
        policy = QStringLiteral("disabled");
    } else if (wdaExcludeSupported) {
        SetLastError(0);
        ok = SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE) != FALSE;
        gle = ok ? 0 : GetLastError();
        policy = QStringLiteral("WDA_EXCLUDEFROMCAPTURE");
        if (!ok && wcaDdaSupported) {
            // 极少数新系统上 WDA 失败时退回 DDA 排除，避免完全失去自捕获保护
            SetWindowDisplayAffinity(hwnd, WDA_NONE);
            ok = setExcludedFromDda(hwnd, true, &gle);
            policy = QStringLiteral("WCA_EXCLUDED_FROM_DDA(fallback)");
        }
    } else if (wcaDdaSupported) {
        // 先确保不处于 WDA_MONITOR 状态，再仅从 DXGI Desktop Duplication 排除玻璃窗口。
        SetWindowDisplayAffinity(hwnd, WDA_NONE);
        ok = setExcludedFromDda(hwnd, true, &gle);
        policy = QStringLiteral("WCA_EXCLUDED_FROM_DDA");
    } else {
        policy = QStringLiteral("none-legacy");
        ok = false;
    }

    static QString lastPolicyLog;
    const QString logKey = QStringLiteral("%1|%2|%3|%4|%5")
                               .arg(build).arg(m_captureExcluded).arg(policy)
                               .arg(ok).arg(gle);
    if (logKey != lastPolicyLog) {
        lastPolicyLog = logKey;
        diagLog(QStringLiteral("capture exclusion: build=%1 enabled=%2 policy=%3 ok=%4 gle=%5")
                    .arg(build).arg(m_captureExcluded).arg(policy).arg(ok).arg(gle));
    }
    if (!ok) {
        std::fprintf(stderr,
                     "[GlassWindow] capture exclusion(%s) FAILED build=%u gle=%lu\n",
                     qPrintable(policy), static_cast<unsigned>(build),
                     static_cast<unsigned long>(gle));
        std::fflush(stderr);
    }
}

void GlassBackdropWindow::setCaptureExcluded(bool on) {
    m_captureExcluded = on;
    if (m_hwndSelf && IsWindow(m_hwndSelf))
        applyCaptureExclusion();
}

void GlassBackdropWindow::applyNativeFlags() {
    if (!m_hwndSelf || !IsWindow(m_hwndSelf))
        return;
    const LONG_PTR ex = GetWindowLongPtrW(m_hwndSelf, GWL_EXSTYLE);
    // 注意：不手动加 WS_EX_LAYERED —— Qt 因 WA_TranslucentBackground 自动补
    // （实测 WDA 过滤在 Qt 分层路径下依然有效，见 test/phase2 证据）
    SetWindowLongPtrW(m_hwndSelf, GWL_EXSTYLE,
                      ex | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
    applyCaptureExclusion();
    m_flagsApplied = true;
}

void GlassBackdropWindow::initializeGL() {
    const qint64 tEnter = g_diagT.elapsed();
    QElapsedTimer sw;
    sw.start();
    // 测试钩子：强制模拟 GPU/GL 初始化失败，验证宿主自动回退伪玻璃
    if (qEnvironmentVariableIsSet("WGR_GLASS_FORCE_FAIL")) {
        m_glOk = false;
        m_glInfo = QStringLiteral("forced GL init failure (test hook WGR_GLASS_FORCE_FAIL)");
        emit glReady(false, m_glInfo);
        diagLog(QStringLiteral("initializeGL forced fail (test hook)"));
        qWarning().noquote() << "[GlassWindow]" << m_glInfo;
        return;
    }
    m_glOk = m_renderer.initialize();
    if (m_glOk) {
        m_renderer.setConfig(m_cfg);
        if (QOpenGLContext *ctx = context()) {
            connect(ctx, &QOpenGLContext::aboutToBeDestroyed, this, [this]() {
                // 上下文即将销毁且当前已 current：直接释放，不再 makeCurrent
                if (m_glOk) {
                    m_renderer.release();
                    m_glOk = false;
                }
            }, Qt::DirectConnection);
        }
    }
    QString info;
    if (QOpenGLContext *ctx = QOpenGLContext::currentContext()) {
        const GLubyte *ver = ctx->functions()->glGetString(GL_VERSION);
        const GLubyte *dev = ctx->functions()->glGetString(GL_RENDERER);
        info = QStringLiteral("GL %1 | %2")
                   .arg(QString::fromLatin1(reinterpret_cast<const char *>(ver)))
                   .arg(QString::fromLatin1(reinterpret_cast<const char *>(dev)));
    }
    m_glInfo = m_glOk ? info : QStringLiteral("GlassRenderer initialize() failed");
    emit glReady(m_glOk, m_glInfo);
    diagLog(QStringLiteral("initializeGL enter@%1ms done=%2ms ok=%3 | %4")
                .arg(tEnter).arg(sw.elapsed()).arg(m_glOk).arg(m_glInfo));
    if (!m_glOk)
        qWarning().noquote() << "[GlassWindow]" << m_glInfo;
}

void GlassBackdropWindow::resizeEvent(QResizeEvent *e) {
    QOpenGLWidget::resizeEvent(e);
    const float dpr = float(devicePixelRatioF());
    m_renderer.resize(qMax(1, int(width() * dpr)), qMax(1, int(height() * dpr)));
}

void GlassBackdropWindow::showEvent(QShowEvent *e) {
    QOpenGLWidget::showEvent(e);
    if (!g_diagShowSeen) {
        g_diagShowSeen = true;
        diagLog(QStringLiteral("showEvent (t=%1ms)").arg(g_diagT.elapsed()));
    }
    if (!m_flagsApplied)
        applyNativeFlags();
    applyCaptureExclusion();
    if (m_hwndSelf && IsWindow(m_hwndSelf.load())) {
        if (m_hwndBelow && IsWindow(m_hwndBelow)) {
            SetWindowPos(m_hwndSelf.load(), m_hwndBelow, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        } else {
            SetWindowPos(m_hwndSelf.load(), HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            m_topmostApplied = true;
        }
    }
    clearFocus();
    // UI-4.1：恢复显示 → 唤醒采样线程、重置统计窗口并从当前背景立即渲染一帧
    m_capForceFresh = true;
    m_visibleCapture = true;
    m_capCv.notify_all();
    if (m_running) {
        m_lastStatsMs = 0;
        m_frameCount = 0;
        m_fpsShown = 0.0;
        m_needsRender = true;
        m_tickClock.restart();
        if (!m_timer.isActive())
            m_timer.start(0);
    }
}

void GlassBackdropWindow::hideEvent(QHideEvent *e) {
    // UI-4.1：收起/隐藏时停止 GUI 渲染定时器，采样线程进入条件变量等待（零 BitBlt/零 GL）
    m_visibleCapture = false;
    m_timer.stop();
    m_capCv.notify_all();
    QOpenGLWidget::hideEvent(e);
}

bool GlassBackdropWindow::event(QEvent *e) {
    // 拒绝激活：玻璃窗口永不成为前台窗口（配合 WS_EX_NOACTIVATE）
    if (e->type() == QEvent::WindowActivate)
        return true;
    // 诊断：首次收到重绘/曝光请求的时间点（若从未到达 → initializeGL 不会执行）
    if ((e->type() == QEvent::UpdateRequest || e->type() == QEvent::Expose)
        && !g_diagUpdateSeen) {
        g_diagUpdateSeen = true;
        diagLog(QStringLiteral("update/expose request (t=%1ms)").arg(g_diagT.elapsed()));
    }
    return QOpenGLWidget::event(e);
}

void GlassBackdropWindow::syncFollowAndZOrder() {
    if (!m_hwndSelf || !IsWindow(m_hwndSelf))
        return;
    if (m_followMode == FollowMode::ExactWindow) {
        // 与目标窗口完全同矩形（UI-4 QML 工具栏多区域玻璃）
        if (!m_hwndBelow || !IsWindow(m_hwndBelow))
            return;
        RECT tr{};
        if (!GetWindowRect(m_hwndBelow, &tr))
            return;
        const bool same = m_lastTargetValid
                          && memcmp(&tr, &m_lastTargetRect, sizeof(RECT)) == 0;
        --m_zReassertCountdown;
        if (!same || m_zReassertCountdown <= 0) {
            SetWindowPos(m_hwndSelf, m_hwndBelow, tr.left, tr.top,
                         tr.right - tr.left, tr.bottom - tr.top, SWP_NOACTIVATE);
            m_lastTargetRect = tr;
            m_lastTargetValid = true;
            m_zReassertCountdown = 60;
        }
        return;
    }
    if (m_followMode == FollowMode::Aligned) {
        // 与目标窗口内的内容矩形精确对齐（Toolbar 集成：玻璃铺在 QSS 面板正后方，
        // Z 序插在目标窗口正下）。目标窗口移动/缩放或内容矩形变化时下一帧重对齐。
        if (!m_hwndBelow || !IsWindow(m_hwndBelow))
            return;
        RECT tr{};
        if (!GetWindowRect(m_hwndBelow, &tr))
            return;
        const double dpr = devicePixelRatioF();
        RECT want;
        want.left = tr.left + LONG(m_followContent.x() * dpr);
        want.top = tr.top + LONG(m_followContent.y() * dpr);
        want.right = tr.left + LONG((m_followContent.x() + m_followContent.width()) * dpr);
        want.bottom = tr.top + LONG((m_followContent.y() + m_followContent.height()) * dpr);
        const bool same = m_lastTargetValid
                          && memcmp(&want, &m_lastTargetRect, sizeof(RECT)) == 0;
        --m_zReassertCountdown;
        if (!same || m_zReassertCountdown <= 0) {
            SetWindowPos(m_hwndSelf, m_hwndBelow,
                         want.left, want.top,
                         want.right - want.left, want.bottom - want.top, SWP_NOACTIVATE);
            m_lastTargetRect = want;
            m_lastTargetValid = true;
            m_zReassertCountdown = 60;
        }
        return;
    }
    const int selfH = qMax(1, int(height() * devicePixelRatioF()));
    if (m_hwndBelow && IsWindow(m_hwndBelow)) {
        RECT tr{};
        if (!GetWindowRect(m_hwndBelow, &tr))
            return;
        // 缓存命中（目标矩形与自身高度都没变）→ 跳过 SetWindowPos；
        // 每 60 帧（约 2s）仍重申一次 Z 序，防止层级被第三方窗口挤动
        const bool same = m_lastTargetValid
                          && memcmp(&tr, &m_lastTargetRect, sizeof(RECT)) == 0
                          && selfH == m_lastSelfH;
        --m_zReassertCountdown;
        if (!same || m_zReassertCountdown <= 0) {
            SetWindowPos(m_hwndSelf, m_hwndBelow, tr.left, tr.bottom + kFollowGap,
                         tr.right - tr.left, selfH, SWP_NOACTIVATE);
            m_lastTargetRect = tr;
            m_lastSelfH = selfH;
            m_lastTargetValid = true;
            m_zReassertCountdown = 60;
        }
    } else {
        // 无跟随目标：置顶层兜底（底部会被全屏置顶应用遮挡而不可见）
        if (!m_topmostApplied) {
            SetWindowPos(m_hwndSelf, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            m_topmostApplied = true;
        }
    }
}

void GlassBackdropWindow::captureLoop() {
    // 工作线程：只做 GDI 采样，不触碰任何 GL / Qt 窗口对象
    BackdropSource src;
    src.setWindowCaptureTarget(m_captureWindow.load());
    HWND seenTarget = m_captureWindow.load();
    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    const int fps = m_fps > 0 ? m_fps : 30;
    const double frameMs = 1000.0 / double(fps);
    const double idleMs = 1000.0 / 15.0;   // 背景连续无变化时降频到 15Hz 继续探测
    int unchangedStreak = 0;
    bool forceFresh = false;
    auto waitInterruptible = [this](int ms) {
        std::unique_lock<std::mutex> lk(m_capWaitMtx);
        m_capCv.wait_for(lk, std::chrono::milliseconds(ms), [this] {
            return !m_capRun.load() || !m_visibleCapture.load();
        });
    };
    while (m_capRun.load()) {
        if (!m_visibleCapture.load()) {
            unchangedStreak = 0;
            std::unique_lock<std::mutex> lk(m_capWaitMtx);
            m_capCv.wait_for(lk, std::chrono::milliseconds(200), [this] {
                return !m_capRun.load() || m_visibleCapture.load();
            });
            continue;
        }
        LARGE_INTEGER t0{};
        QueryPerformanceCounter(&t0);
        const HWND wantTarget = m_captureWindow.load();
        if (wantTarget != seenTarget) {
            seenTarget = wantTarget;
            src.setWindowCaptureTarget(wantTarget);
            forceFresh = true;
        }
        if (m_capForceFresh.exchange(false))
            forceFresh = true;
        const HWND self = m_hwndSelf.load();
        if (!self || !IsWindow(self) || !IsWindowVisible(self)) {
            waitInterruptible(30);
            unchangedStreak = 0;
            continue;
        }
        RECT r{};
        if (!GetWindowRect(self, &r)) {
            waitInterruptible(30);
            unchangedStreak = 0;
            continue;
        }
        const int w = int(r.right - r.left);
        const int h = int(r.bottom - r.top);
        if (w <= 0 || h <= 0) {
            waitInterruptible(30);
            unchangedStreak = 0;
            continue;
        }
        if (!src.ensureSize(w, h)) {
            std::lock_guard<std::mutex> lk(m_capMtx);
            m_capStats = src.stats();
            m_capStatsErr = src.stats().lastError;
            waitInterruptible(50);
            continue;
        }
        QImage img;
        bool changed = false;
        const bool ok = forceFresh
            ? src.grab(QPoint(r.left, r.top), img)          // 强制产出（重置差异基线由调用方处理）
            : src.grab(QPoint(r.left, r.top), img, &changed);
        forceFresh = false;
        {
            std::lock_guard<std::mutex> lk(m_capMtx);
            m_capStats = src.stats();
            if (ok) {
                m_capStatsErr.clear();
                if (!img.isNull()) {   // 新帧（像素变化或强制产出）；未变化时 out 保持空
                    m_capLatest = img;
                    m_capFresh = true;
                }
            } else {
                m_capStatsErr = src.stats().lastError;
            }
        }
        // UI-4.1：新帧就绪立刻投递 GUI 唤醒事件，让 update/paint 在 BitBlt 之后的
        // 采样线程休眠窗口内完成渲染与 DWM 呈现，避免固定 30Hz GUI 定时器与下一次
        // BitBlt 相位碰撞（此前实测把平均帧率压到 ~19-20fps）。
        if (ok && !img.isNull() && m_visibleCapture.load()
            && !m_wakePending.exchange(true)) {
            QMetaObject::invokeMethod(this, [this]() { onCaptureReady(); },
                                      Qt::QueuedConnection);
        }
        if (ok && !img.isNull()) {
            unchangedStreak = 0;
        } else if (ok) {
            ++unchangedStreak;
        }
        // 节流到渲染帧率：GUI 以 30fps 消费，采样同步 30Hz；背景长时间无变化时
        // 降频到 15Hz 继续探测变化（避免持续 30Hz BitBlt 空转），一旦变化立刻恢复 30Hz。
        LARGE_INTEGER t1{};
        QueryPerformanceCounter(&t1);
        const double elapsedMs = freq.QuadPart > 0
            ? double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(freq.QuadPart) : 0.0;
        const double targetMs = unchangedStreak >= 12 ? qMax(frameMs, idleMs) : frameMs;
        if (m_capRun) {
            const int sleepMs = int(targetMs - elapsedMs);
            if (sleepMs > 1)
                waitInterruptible(sleepMs);
        }
    }
    src.release();
}

void GlassBackdropWindow::onCaptureReady() {
    m_wakePending.store(false);
    if (!m_running || !m_glOk || !m_visibleCapture.load())
        return;
    QImage frame;
    {
        std::lock_guard<std::mutex> lk(m_capMtx);
        if (m_capFresh) {
            frame = m_capLatest;
            m_capFresh = false;
        }
    }
    if (!frame.isNull()) {
        QElapsedTimer ut;
        ut.start();
        m_renderer.setBackgroundTexture(frame);
        m_setBgMsAvg = m_setBgMsAvg * 0.9 + double(ut.nsecsElapsed()) / 1e6 * 0.1;
        m_needsRender = true;
    }
    if (m_needsRender) {
        m_needsRender = false;
        update();
    }
}

void GlassBackdropWindow::scheduleNextTick() {
    if (!m_running || !isVisible() || !m_glOk)
        return;
    const double frameMs = 1000.0 / double(m_fps > 0 ? m_fps : 30);
    const qint64 elapsedMs = m_tickClock.isValid() ? m_tickClock.elapsed() : 0;
    const int delay = int(qBound<qint64>(qint64(1), qint64(qRound(frameMs - double(elapsedMs))), qint64(250)));
    m_timer.start(delay);
}

void GlassBackdropWindow::sampleFrame() {
    m_tickClock.restart();
    if (!m_running || !m_glOk || !isVisible())
        return;
    syncFollowAndZOrder();

    // 取工作线程的最新帧（生产者-消费者）；无新帧则完全跳过上传/模糊/重绘
    QImage frame;
    bool fresh = false;
    {
        std::lock_guard<std::mutex> lk(m_capMtx);
        if (m_capFresh) {
            frame = m_capLatest;
            m_capFresh = false;
            fresh = true;
        }
    }
    if (fresh && !frame.isNull()) {
        QElapsedTimer ut;
        ut.start();
        m_renderer.setBackgroundTexture(frame);   // 仅保存隐式共享引用，真正上传在 paintGL
        m_setBgMsAvg = m_setBgMsAvg * 0.9
                       + double(ut.nsecsElapsed()) / 1e6 * 0.1;
        m_needsRender = true;
    }

    if (fresh || m_needsRender) {
        m_needsRender = false;
        update();   // 仅在出现新背景帧/区域变化/主题变化/重新显示时触发 paintGL
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastStatsMs == 0)
        m_lastStatsMs = now;
    if (now - m_lastStatsMs >= 1000) {
        const double elapsed = double(now - m_lastStatsMs) / 1000.0;
        // 真实渲染帧率：统计窗口内实际进入 paintGL 的次数（不是定时器 tick 次数）
        m_fpsShown = double(m_frameCount) / qMax(elapsed, 0.001);
        m_frameCount = 0;
        m_lastStatsMs = now;
        BackdropSource::Stats st = backdropStats();
        emit statsUpdated(m_fpsShown, st.avgSampleMs, st.lastOk,
                          st.lastOk ? QString() : m_capStatsErr);
    }
    scheduleNextTick();
}

void GlassBackdropWindow::paintGL() {
    if (!m_glOk)
        return;
    ++m_frameCount;
    ++m_renderedFrames;
    QElapsedTimer pt;
    pt.start();
    // 每帧清透明：QOpenGLWidget 的 FBO 帧间保留，不清屏会残留上一帧
    auto *f = QOpenGLContext::currentContext()->functions();
    f->glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    f->glClear(GL_COLOR_BUFFER_BIT);
    const float dpr = float(devicePixelRatioF());
    if (m_useRegions && !m_regions.isEmpty()) {
        QVector<GlassRegion> rs;
        rs.reserve(m_regions.size());
        const double winHpx = double(height()) * dpr;
        for (const GlassRegionLogical &r : m_regions) {
            if (r.rect.width() <= 0.0 || r.rect.height() <= 0.0)
                continue;
            const double x = r.rect.x() * dpr;
            const double w = r.rect.width() * dpr;
            const double h = r.rect.height() * dpr;
            // 逻辑左上 → GL 左下原点
            const double yGL = winHpx - (r.rect.y() + r.rect.height()) * dpr;
            rs.push_back(GlassRegion{QRectF(x, yGL, w, h),
                                     float(r.radius * dpr), float(r.opacity)});
        }
        m_renderer.renderRegions(rs);
    } else {
        const QRectF glassRectGL(0.0, 0.0, double(width()) * dpr, double(height()) * dpr);
        m_renderer.render(glassRectGL);   // 玻璃覆盖整窗（GL 坐标，原点左下）
    }
    m_paintMsAvg = m_paintMsAvg * 0.9 + double(pt.nsecsElapsed()) / 1e6 * 0.1;
    m_needsRender = false;
}

BackdropSource::Stats GlassBackdropWindow::backdropStats() const {
    std::lock_guard<std::mutex> lk(m_capMtx);
    return m_capStats;
}
