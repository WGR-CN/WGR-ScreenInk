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
    m_regions = regions;
    m_useRegions = !regions.isEmpty();
    update();
}

void GlassBackdropWindow::clearGlassRegions() {
    m_regions.clear();
    m_useRegions = false;
    update();
}

void GlassBackdropWindow::setThemeDark(bool dark) {
    m_darkTheme = dark;
    m_cfg = dark ? GlassConfig::modernDark() : GlassConfig::modernLight();
    m_renderer.setConfig(m_cfg);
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
    m_hwndSelf = reinterpret_cast<HWND>(winId());   // 强制创建原生窗口
    applyNativeFlags();
    setVisible(true);
    // Z 序：有跟随目标 → 插到目标正下方；无目标 → 置顶层兜底（保证可见）
    if (m_hwndBelow && IsWindow(m_hwndBelow)) {
        SetWindowPos(m_hwndSelf, m_hwndBelow, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        SetWindowPos(m_hwndSelf, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        m_topmostApplied = true;
    }
    clearFocus();
    if (!m_timer.isActive())
        m_timer.start(1000 / m_fps);
    // 工作线程：BitBlt 与 DWM 合成同步（实测 ~17-19ms），GUI 线程直采会拖垮帧率
    if (!m_capRun) {
        m_capRun = true;
        m_capThread = std::thread(&GlassBackdropWindow::captureLoop, this);
    }
}

void GlassBackdropWindow::stop() {
    m_timer.stop();
    if (m_capRun) {
        m_capRun = false;
        if (m_capThread.joinable())
            m_capThread.join();
    }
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

void GlassBackdropWindow::setCaptureExcluded(bool on) {
    m_captureExcluded = on;
    if (m_hwndSelf && IsWindow(m_hwndSelf)) {
        // 运行时可切换：探测与截图验证需要临时关闭排除
        // 实测要求：不假定生效，记录返回值与错误码供探测程序判定
        const BOOL ok = SetWindowDisplayAffinity(m_hwndSelf,
                                                 on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
        if (!ok) {
            std::fprintf(stderr, "[GlassWindow] SetWindowDisplayAffinity(%s) FAILED gle=%lu\n",
                         on ? "WDA_EXCLUDEFROMCAPTURE" : "WDA_NONE", GetLastError());
            std::fflush(stderr);
        }
    }
}

void GlassBackdropWindow::applyNativeFlags() {
    if (!m_hwndSelf || !IsWindow(m_hwndSelf))
        return;
    const LONG_PTR ex = GetWindowLongPtrW(m_hwndSelf, GWL_EXSTYLE);
    // 注意：不手动加 WS_EX_LAYERED —— Qt 因 WA_TranslucentBackground 自动补
    // （实测 WDA 过滤在 Qt 分层路径下依然有效，见 test/phase2 证据）
    SetWindowLongPtrW(m_hwndSelf, GWL_EXSTYLE,
                      ex | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
    const BOOL ok = SetWindowDisplayAffinity(m_hwndSelf,
                                             m_captureExcluded ? WDA_EXCLUDEFROMCAPTURE
                                                               : WDA_NONE);
    if (!ok) {
        std::fprintf(stderr,
                     "[GlassWindow] applyNativeFlags SetWindowDisplayAffinity FAILED gle=%lu\n",
                     GetLastError());
        std::fflush(stderr);
    }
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
    if (m_hwndSelf && IsWindow(m_hwndSelf)) {
        if (m_hwndBelow && IsWindow(m_hwndBelow)) {
            SetWindowPos(m_hwndSelf, m_hwndBelow, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        } else {
            SetWindowPos(m_hwndSelf, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            m_topmostApplied = true;
        }
    }
    clearFocus();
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
    LARGE_INTEGER freq{}, t0{};
    QueryPerformanceFrequency(&freq);
    const int fps = m_fps > 0 ? m_fps : 30;
    const double frameMs = 1000.0 / double(fps);
    while (m_capRun) {
        QueryPerformanceCounter(&t0);
        const HWND wantTarget = m_captureWindow.load();
        if (wantTarget != seenTarget) {
            seenTarget = wantTarget;
            src.setWindowCaptureTarget(wantTarget);
        }
        const HWND self = m_hwndSelf;
        if (!self || !IsWindow(self) || !IsWindowVisible(self)) {
            Sleep(20);
            continue;
        }
        RECT r{};
        if (!GetWindowRect(self, &r)) {
            Sleep(20);
            continue;
        }
        const int w = int(r.right - r.left);
        const int h = int(r.bottom - r.top);
        if (w <= 0 || h <= 0) {
            Sleep(20);
            continue;
        }
        if (!src.ensureSize(w, h)) {
            std::lock_guard<std::mutex> lk(m_capMtx);
            m_capStats = src.stats();
            m_capStatsErr = src.stats().lastError;
            Sleep(50);
            continue;
        }
        QImage img;
        if (src.grab(QPoint(r.left, r.top), img)) {
            std::lock_guard<std::mutex> lk(m_capMtx);
            m_capLatest = img;
            m_capFresh = true;
            m_capStats = src.stats();
        } else {
            std::lock_guard<std::mutex> lk(m_capMtx);
            m_capStats = src.stats();
            m_capStatsErr = src.stats().lastError;
        }
        // 节流到渲染帧率：GUI 以 30fps 消费，采样同步 30Hz。
        // BitBlt 与 DWM 合成同步（~16.5ms 等待），全速连续采样会与玻璃自身
        // 的 present 争抢合成槽位（实测把帧率压到 ~21fps）；降到 30Hz 后双方错峰。
        LARGE_INTEGER t1{};
        QueryPerformanceCounter(&t1);
        const double elapsedMs = freq.QuadPart > 0
            ? double(t1.QuadPart - t0.QuadPart) * 1000.0 / double(freq.QuadPart) : 0.0;
        if (m_capRun) {
            const int sleepMs = int(frameMs - elapsedMs);
            if (sleepMs > 1)
                Sleep(sleepMs);
        }
    }
    src.release();
}

void GlassBackdropWindow::sampleFrame() {
    if (!m_glOk || !isVisible())
        return;
    syncFollowAndZOrder();

    // 取工作线程的最新帧（生产者-消费者；无新帧则复用上一帧背景渲染）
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
        m_renderer.setBackgroundTexture(frame);   // 内部格式转换+翻转+上传（GUI 线程）
        m_uploadMsAvg = m_uploadMsAvg * 0.9
                        + double(ut.nsecsElapsed()) / 1e6 * 0.1;
    }

    ++m_frameCount;
    update();   // 触发 paintGL

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastStatsMs == 0)
        m_lastStatsMs = now;
    if (now - m_lastStatsMs >= 1000) {
        const double elapsed = double(now - m_lastStatsMs) / 1000.0;
        m_fpsShown = double(m_frameCount) / qMax(elapsed, 0.001);
        m_frameCount = 0;
        m_lastStatsMs = now;
        BackdropSource::Stats st = backdropStats();
        emit statsUpdated(m_fpsShown, st.avgSampleMs, st.lastOk,
                          st.lastOk ? QString() : m_capStatsErr);
    }
}

void GlassBackdropWindow::paintGL() {
    if (!m_glOk)
        return;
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
}

BackdropSource::Stats GlassBackdropWindow::backdropStats() const {
    std::lock_guard<std::mutex> lk(m_capMtx);
    return m_capStats;
}
