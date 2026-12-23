// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
// Phase 2 独立测试：真实 Windows 桌面上的 GPU 液态玻璃窗口
//   1) 显示玻璃窗口并实时模糊/折射桌面背景（独立程序，不接入生产 WGR.exe）
//   2) 验证鼠标穿透 / 不抢焦点 / Z 序 / 移动缩放 / 隐藏显示
//   3) 探测 WDA_EXCLUDEFROMCAPTURE 在 GDI BitBlt 路径下的真实行为（不假定）
//      方法：同一采样路径下 WDA 关/开 60ms 内连拍对拍（A/B），背景变化可忽略，
//            对拍差值≈玻璃本身 → WDA 过滤有效即生产采样路径无自捕获
//   4) 30 秒浸泡：帧率 / 采样耗时 / GDI&USER 句柄稳定性
// 模式：无参=交互面板 | --probe=排除机制探测(退出码 0=排除正确/10=黑块/11=递归/1=错误)
//       --verify=全自动 10 项验收（顺序链执行，证据落 test/phase2/）
// 输出通道：printf(stdout)（Windows 下 Qt 日志无调试器时进 OutputDebugString，不可靠）
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <timeapi.h>
#include <QApplication>
#include <QWidget>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QDateTime>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QPainter>
#include <QDir>
#include <QImage>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <vector>

#include "../src/glass/GlassBackdropWindow.h"
#include "../src/glass/BackdropSource.h"
#include "../src/glass/GlassConfig.h"

namespace {

const QString kEvidenceDir = QStringLiteral("D:/WGR-ScreenInk/test/phase2");
int g_failures = 0;

void check(bool ok, const char *what) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok)
        ++g_failures;
}

void savePng(const QImage &img, const QString &path) {
    if (img.save(path))
        std::printf("evidence saved: %s\n", qUtf8Printable(path));
    else
        std::printf("evidence PNG save FAILED: %s\n", qUtf8Printable(path));
    std::fflush(stdout);
}

// 平均通道差（0~255）：两张图缩到 64x24 后逐像素比较
double quickDiff(const QImage &x, const QImage &y) {
    if (x.isNull() || y.isNull())
        return -1.0;
    const QImage a = x.convertToFormat(QImage::Format_RGB32)
                         .scaled(64, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage b = y.convertToFormat(QImage::Format_RGB32)
                         .scaled(64, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double sumDiff = 0.0;
    const int n = 64 * 24;
    for (int row = 0; row < 24; ++row)
        for (int col = 0; col < 64; ++col) {
            const QRgb pa = a.pixel(col, row);
            const QRgb pb = b.pixel(col, row);
            sumDiff += (std::abs(qRed(pa) - qRed(pb)) + std::abs(qGreen(pa) - qGreen(pb))
                        + std::abs(qBlue(pa) - qBlue(pb))) / 3.0;
        }
    return sumDiff / n;
}

double meanLum(const QImage &img) {
    const QImage a = img.convertToFormat(QImage::Format_RGB32)
                         .scaled(64, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double sum = 0.0;
    const int n = 64 * 24;
    for (int row = 0; row < 24; ++row)
        for (int col = 0; col < 64; ++col) {
            const QRgb p = a.pixel(col, row);
            sum += 0.2126 * qRed(p) + 0.7152 * qGreen(p) + 0.0722 * qBlue(p);
        }
    return sum / n;
}

// GDI 全屏区域截图（物理像素矩形）——用于生成带玻璃的桌面证据图
bool captureScreenRect(const QRect &phys, QImage &out) {
    const int w = phys.width(), h = phys.height();
    if (w <= 0 || h <= 0)
        return false;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits)
        return false;
    HDC mem = CreateCompatibleDC(nullptr);
    const HGDIOBJ old = SelectObject(mem, dib);
    HDC screen = GetDC(nullptr);
    const bool ok = BitBlt(mem, 0, 0, w, h, screen, phys.x(), phys.y(), SRCCOPY) != FALSE;
    ReleaseDC(nullptr, screen);
    if (ok)
        out = QImage(reinterpret_cast<const uchar *>(bits), w, h, w * 4,
                     QImage::Format_RGB32).copy();
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(dib);
    return ok;
}

// 采样玻璃窗口区域的背景（独立采样器实例，不干扰玻璃的采样循环）
bool probeBackdrop(HWND glassHwnd, QImage &out, bool includeLayered) {
    RECT r{};
    if (!GetWindowRect(glassHwnd, &r))
        return false;
    BackdropSource probe;
    probe.setIncludeLayered(includeLayered);
    if (!probe.ensureSize(int(r.right - r.left), int(r.bottom - r.top)))
        return false;
    return probe.grab(QPoint(r.left, r.top), out);
}

} // namespace

// 动态图案窗口：放在玻璃正下方 Z 序，验证“背景内容变化能及时更新”
class PatternWindow : public QWidget {
public:
    PatternWindow() {
        // 置顶 + 不激活 + 无焦点：玻璃点击穿透测试时承接点击且不抢焦点
        setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setFocusPolicy(Qt::NoFocus);
        connect(&m_timer, &QTimer::timeout, this, QOverload<>::of(&QWidget::update));
    }
    void start() {
        m_t0 = QDateTime::currentMSecsSinceEpoch();
        show();
        m_timer.start(33);
    }
    void stop() { m_timer.stop(); hide(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const qint64 t = QDateTime::currentMSecsSinceEpoch() - m_t0;
        // 横向色相渐变 + 移动白条：相邻帧差异显著，便于采样差分判定
        for (int x = 0; x < width(); x += 8) {
            const int hue = int((t / 6 + x * 2) % 360);
            p.fillRect(x, 0, 8, height(), QColor::fromHsv(hue, 200, 230));
        }
        const int span = qMax(height() * 2, 1);
        const int bandY = int((t / 5) % span) - height() / 2;
        p.fillRect(0, bandY, width(), height() / 5, QColor(255, 255, 255, 220));
    }

private:
    QTimer m_timer;
    qint64 m_t0 = 0;
};

namespace {
// verify 顺序链的共享状态
PatternWindow *s_pattern = nullptr;
QTimer *s_diffTimer = nullptr;
int s_diffTicks = 0, s_diffFails = 0;
QImage s_lastSample;
std::vector<double> s_sampleDiffs;
QSize s_physWHBefore;
DWORD s_gdi0 = 0, s_user0 = 0;
qint64 s_soakStart = 0;
} // namespace

int main(int argc, char *argv[]) {
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(fmt);
    // 提升系统定时器精度：Sleep/QTimer 不再受 15.6ms 粒度拖累（进程内生效）
    timeBeginPeriod(1);
    QApplication app(argc, argv);
    QDir().mkpath(kEvidenceDir);
    const QStringList args = app.arguments();
    const bool probeMode = args.contains(QStringLiteral("--probe"));
    const bool verifyMode = args.contains(QStringLiteral("--verify"));

    GlassBackdropWindow glass;
    GlassConfig cfg;      // 默认参数原样使用（不擅自修改现有参数默认值）
    cfg.clamp();
    glass.renderer().setConfig(cfg);

    bool glOkFlag = false;
    QString glInfo;
    QObject::connect(&glass, &GlassBackdropWindow::glReady,
                     [&](bool ok, const QString &info) { glOkFlag = ok; glInfo = info; });

    // 控制面板：交互模式是操作面板；verify/probe 模式仅作跟随目标与证据参照
    QWidget panel;
    panel.setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint);
    panel.setWindowTitle(QStringLiteral("WGR Glass Phase2 Test"));
    QLabel *status = new QLabel(QStringLiteral("ready"));
    status->setWordWrap(true);
    const HWND panelHwnd = reinterpret_cast<HWND>(panel.winId());

    QImage glassContent;          // 探测基准：玻璃自身渲染内容（grabFramebuffer）

    // 探测例程（--probe、交互按钮、verify 共用）：不假定 WDA 行为，实测并留证。
    // 同路径对拍：B（WDA关，玻璃可见）→ 开 WDA → 60ms 后 A（WDA开）。
    // 背景在 60ms 内变化可忽略；若 diff(A,B) 显著（>10）→ WDA 把玻璃从捕获中滤掉了
    //   → 生产采样路径（WDA 常开）无自捕获。
    auto runProbe = [&](QString &verdictOut) {
        const HWND gh = reinterpret_cast<HWND>(glass.winId());
        // 诊断：玻璃窗口状态与位置
        {
            RECT g{}, p{};
            GetWindowRect(gh, &g);
            GetWindowRect(panelHwnd, &p);
            const LONG_PTR ex = GetWindowLongPtrW(gh, GWL_EXSTYLE);
            DWORD aff = 0;
            GetWindowDisplayAffinity(gh, &aff);
            std::printf("[diag] glass rect=(%ld,%ld)-(%ld,%ld) visible=%d exstyle=0x%lx "
                        "affinity=0x%lx dpr=%.2f\n",
                        g.left, g.top, g.right, g.bottom,
                        int(IsWindowVisible(gh)), (unsigned long)(ex), (unsigned long)(aff),
                        glass.devicePixelRatioF());
            std::printf("[diag] panel rect=(%ld,%ld)-(%ld,%ld)\n",
                        p.left, p.top, p.right, p.bottom);
            std::fflush(stdout);
        }
        glassContent = glass.grabFramebuffer();
        if (glassContent.isNull()) {
            verdictOut = QStringLiteral("PROBE_ERROR");
            return;
        }
        savePng(glassContent, kEvidenceDir + QStringLiteral("/glass_content.png"));

        QImage a, b;
        glass.setCaptureExcluded(false);   // B：WDA 关 → 玻璃应进入捕获
        {
            QEventLoop w1;
            QTimer::singleShot(120, &w1, &QEventLoop::quit);
            w1.exec();
            if (!probeBackdrop(gh, b, false)) {
                verdictOut = QStringLiteral("PROBE_ERROR");
                glass.setCaptureExcluded(true);
                return;
            }
        }
        glass.setCaptureExcluded(true);    // A：WDA 开 → 生产采样路径
        {
            QEventLoop w2;
            QTimer::singleShot(60, &w2, &QEventLoop::quit);
            w2.exec();
            if (!probeBackdrop(gh, a, false)) {
                verdictOut = QStringLiteral("PROBE_ERROR");
                return;
            }
        }
        savePng(a.convertToFormat(QImage::Format_RGBA8888),
                kEvidenceDir + QStringLiteral("/backdrop_probe_wda_on.png"));
        savePng(b.convertToFormat(QImage::Format_RGBA8888),
                kEvidenceDir + QStringLiteral("/backdrop_probe_wda_off.png"));

        const double lumA = meanLum(a), lumB = meanLum(b);
        const double diffAB = quickDiff(a, b);
        std::printf("[probe] A(WDAon)  meanLum=%.1f\n", lumA);
        std::printf("[probe] B(WDAoff) meanLum=%.1f\n", lumB);
        std::printf("[probe] diff(A,B)=%.1f (阈值10：>10=WDA把玻璃滤出捕获)\n", diffAB);

        if (lumA < 8.0) {
            verdictOut = QStringLiteral("BLACK");
        } else if (diffAB > 10.0) {
            // WDA 生效：A 与 B 差异=玻璃本身 → 生产路径 A 不含玻璃
            verdictOut = QStringLiteral("EXCLUDED_OK");
        } else {
            // 对拍无差异：WDA 未过滤玻璃（自捕获递归）或玻璃根本不可见，均需人工看证据
            verdictOut = QStringLiteral("RECURSION_OR_INVISIBLE");
        }
        std::printf("[probe] verdict=%s\n", qUtf8Printable(verdictOut));
        std::fflush(stdout);
    };

    if (!probeMode) {
        auto *lay = new QVBoxLayout(&panel);
        lay->addWidget(status);
        if (!verifyMode) {
            auto *row1 = new QHBoxLayout;
            auto *btnStart = new QPushButton(QStringLiteral("启动玻璃"));
            auto *btnStop = new QPushButton(QStringLiteral("停止玻璃"));
            row1->addWidget(btnStart);
            row1->addWidget(btnStop);
            auto *row2 = new QHBoxLayout;
            auto *btnProbe = new QPushButton(QStringLiteral("排除探测"));
            auto *btnWda = new QPushButton(QStringLiteral("WDA开关"));
            row2->addWidget(btnProbe);
            row2->addWidget(btnWda);
            auto *row3 = new QHBoxLayout;
            auto *btnShot = new QPushButton(QStringLiteral("桌面截图"));
            auto *btnQuit = new QPushButton(QStringLiteral("退出"));
            row3->addWidget(btnShot);
            row3->addWidget(btnQuit);
            lay->addLayout(row1);
            lay->addLayout(row2);
            lay->addLayout(row3);
            QObject::connect(btnStart, &QPushButton::clicked, [&] { glass.start(30); });
            QObject::connect(btnStop, &QPushButton::clicked, [&] { glass.stop(); });
            QObject::connect(btnWda, &QPushButton::clicked, [&] {
                glass.setCaptureExcluded(!glass.captureExcluded());
            });
            QObject::connect(btnQuit, &QPushButton::clicked, [&] { QApplication::quit(); });
            QObject::connect(btnProbe, &QPushButton::clicked, [&] {
                QString verdict;
                runProbe(verdict);
                status->setText(status->text() + QStringLiteral("\n探测: %1").arg(verdict));
            });
            QObject::connect(btnShot, &QPushButton::clicked, [&] {
                QImage shot;
                const QPoint vTop(GetSystemMetrics(SM_XVIRTUALSCREEN),
                                  GetSystemMetrics(SM_YVIRTUALSCREEN));
                const QPoint vBot(vTop.x() + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                                  vTop.y() + GetSystemMetrics(SM_CYVIRTUALSCREEN));
                if (captureScreenRect(QRect(vTop, vBot), shot))
                    savePng(shot.convertToFormat(QImage::Format_RGBA8888),
                            kEvidenceDir + QStringLiteral("/desktop_%1.png")
                                .arg(QDateTime::currentMSecsSinceEpoch()));
            });
        }
    }

    glass.setGeometry(60, 340, 380, 150);
    glass.setFollowTarget(panelHwnd);

    // 采样统计累计（verify 浸泡用；交互模式刷新状态栏）
    std::vector<double> fpsSamples, bitbltMsSamples, guiMsSamples;
    int sampleFailCount = 0;
    QString lastSampleErr;
    QObject::connect(&glass, &GlassBackdropWindow::statsUpdated,
                     [&](double fps, double sampleMs, bool ok, const QString &err) {
                         fpsSamples.push_back(fps);
                         bitbltMsSamples.push_back(sampleMs);
                         guiMsSamples.push_back(glass.uploadMsAvg() + glass.paintMsAvg());
                         if (!ok) {
                             ++sampleFailCount;
                             lastSampleErr = err;
                         }
                         if (!verifyMode && !probeMode) {
                             status->setText(QStringLiteral(
                                                 "GL: %1\nFPS: %2  BitBlt: %3 ms  GUI帧: %4 ms\n采样失败: %5 %6")
                                                 .arg(glInfo)
                                                 .arg(fps, 0, 'f', 1)
                                                 .arg(sampleMs, 0, 'f', 2)
                                                 .arg(glass.uploadMsAvg() + glass.paintMsAvg(),
                                                      0, 'f', 2)
                                                 .arg(sampleFailCount)
                                                 .arg(err));
                         }
                     });

    if (probeMode) {
        panel.setAttribute(Qt::WA_ShowWithoutActivating);   // 授课机测试不抢焦点
        panel.show();
        glass.start(30);
        QTimer::singleShot(1200, &app, [&] {
            QString verdict;
            runProbe(verdict);
            std::printf("probe verdict: %s\n", qUtf8Printable(verdict));
            std::fflush(stdout);
            if (verdict == QStringLiteral("EXCLUDED_OK")) std::exit(0);
            if (verdict == QStringLiteral("BLACK")) std::exit(10);
            if (verdict == QStringLiteral("RECURSION_OR_INVISIBLE")) std::exit(11);
            std::exit(1);
        });
        return app.exec();
    }

    if (verifyMode) {
        // 顺序链：每步执行完再调度下一步，杜绝 CoarseTimer 松弛导致的乱序
        struct Step { int delayMs; std::function<void()> fn; };
        std::vector<Step> steps;
        int stepIdx = 0;
        QTimer chainTimer;
        chainTimer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&chainTimer, &QTimer::timeout, &app, [&] {
            chainTimer.stop();
            if (stepIdx >= int(steps.size()))
                return;
            steps[stepIdx].fn();
            ++stepIdx;
            if (stepIdx < int(steps.size()))
                chainTimer.start(steps[stepIdx].delayMs);
        });

        s_pattern = new PatternWindow;
        panel.setAttribute(Qt::WA_ShowWithoutActivating);
        panel.resize(380, 220);
        panel.show();
        glass.start(30);
        std::printf("== Phase2 verify sequence start ==\n");
        std::fflush(stdout);

        // 前置：GL 初始化 + AC5a 跟随定位
        steps.push_back({700, [&] {
            check(glOkFlag, "前置: GL 3.3 初始化与着色器就绪");
            std::printf("GL info: %s\n", qUtf8Printable(glInfo));
            RECT g{}, p{};
            GetWindowRect(reinterpret_cast<HWND>(glass.winId()), &g);
            GetWindowRect(panelHwnd, &p);
            const int gap = int(g.top - p.bottom);
            std::printf("[verify] panel bottom=%ld glass top=%ld gap=%d\n",
                        p.bottom, g.top, gap);
            check(gap >= 0 && gap < 40, "AC5a: 玻璃跟随目标（贴在目标窗口正下方）");
            std::fflush(stdout);
        }});
        // AC6 排除探测（对拍法）
        steps.push_back({250, [&] {
            QString verdict;
            runProbe(verdict);
            check(verdict == QStringLiteral("EXCLUDED_OK"),
                  "AC6: 玻璃不捕获自身（WDA 对拍实测有效）");
            std::fflush(stdout);
        }});
        // AC4 背景内容变化及时更新：玻璃正下方放动态图案，连续采样差分
        steps.push_back({200, [&] {
            s_pattern->setGeometry(glass.geometry());
            SetWindowPos(reinterpret_cast<HWND>(s_pattern->winId()),
                         reinterpret_cast<HWND>(glass.winId()), 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            s_pattern->start();
            s_lastSample = QImage();
            s_sampleDiffs.clear();
            s_diffTicks = 0;
            s_diffFails = 0;
            if (!s_diffTimer) {
                s_diffTimer = new QTimer(&app);
                QObject::connect(s_diffTimer, &QTimer::timeout, &app, [&glass] {
                    ++s_diffTicks;
                    QImage backdrop;
                    if (!probeBackdrop(reinterpret_cast<HWND>(glass.winId()),
                                       backdrop, false)) {
                        ++s_diffFails;
                        return;
                    }
                    if (!s_lastSample.isNull())
                        s_sampleDiffs.push_back(quickDiff(backdrop, s_lastSample));
                    s_lastSample = backdrop;
                });
            }
            s_diffTimer->start(250);
        }});
        steps.push_back({2100, [&] {
            if (s_diffTimer)
                s_diffTimer->stop();
            s_pattern->stop();
            double avg = 0;
            for (double d : s_sampleDiffs) avg += d;
            avg = s_sampleDiffs.empty() ? 0 : avg / double(s_sampleDiffs.size());
            std::printf("[verify] background update avg diff=%.2f over %d samples "
                        "(ticks=%d fails=%d)\n",
                        avg, int(s_sampleDiffs.size()), s_diffTicks, s_diffFails);
            check(s_diffTicks >= 5 && s_diffFails == 0 && avg > 2.0,
                  "AC4: 背景内容变化能及时更新（动态图案差分）");
            std::fflush(stdout);
        }});
        // AC5b 移动跟随
        steps.push_back({200, [&] { panel.move(panel.x() + 180, panel.y() + 120); }});
        steps.push_back({700, [&] {
            RECT g{}, p{};
            GetWindowRect(reinterpret_cast<HWND>(glass.winId()), &g);
            GetWindowRect(panelHwnd, &p);
            const int gap = int(g.top - p.bottom);
            const int dx = int(g.left - p.left);
            std::printf("[verify] after move: panel bottom=%ld glass top=%ld gap=%d dx=%d\n",
                        p.bottom, g.top, gap, dx);
            check(gap >= 0 && gap < 40 && std::abs(dx) < 20,
                  "AC5b: 玻璃随目标移动而移动");
            std::fflush(stdout);
        }});
        // AC5c/5d 缩放
        steps.push_back({200, [&] {
            panel.resize(460, 220);
            glass.setGeometry(glass.geometry().adjusted(0, 0, 0, 60));
            s_physWHBefore = QSize(glass.backdropStats().w, glass.backdropStats().h);
        }});
        steps.push_back({700, [&] {
            RECT g{}, p{};
            GetWindowRect(reinterpret_cast<HWND>(glass.winId()), &g);
            GetWindowRect(panelHwnd, &p);
            const int wGlass = int(g.right - g.left), wPanel = int(p.right - p.left);
            const QSize nowWH(glass.backdropStats().w, glass.backdropStats().h);
            std::printf("[verify] width glass=%d panel=%d; sample %dx%d -> %dx%d\n",
                        wGlass, wPanel, s_physWHBefore.width(), s_physWHBefore.height(),
                        nowWH.width(), nowWH.height());
            check(std::abs(wGlass - wPanel) <= 8, "AC5c: 玻璃随目标缩放（宽度一致）");
            check(nowWH.height() > s_physWHBefore.height(),
                  "AC5d: 玻璃自身尺寸变化正确反映到采样");
            std::fflush(stdout);
        }});
        // AC7 鼠标穿透与焦点
        steps.push_back({200, [&] {
            const HWND gh = reinterpret_cast<HWND>(glass.winId());
            const LONG_PTR ex = GetWindowLongPtrW(gh, GWL_EXSTYLE);
            // WS_EX_LAYERED 由 Qt 因 WA_TranslucentBackground 自动补上，实测不影响
            // 鼠标穿透与 WDA，因此不再作为否定条件
            const bool styleOk = (ex & WS_EX_TRANSPARENT) && (ex & WS_EX_NOACTIVATE);
            check(styleOk, "AC7 前置: 原生样式 WS_EX_TRANSPARENT|NOACTIVATE");
            RECT g{};
            GetWindowRect(gh, &g);
            const POINT center{(g.left + g.right) / 2, (g.top + g.bottom) / 2};
            const HWND hit = WindowFromPoint(center);
            std::printf("[verify] WindowFromPoint(glass center)=%p (glass=%p)\n", hit, gh);
            check(hit != gh, "AC7a: 玻璃区域命中测试穿透（命中的不是玻璃自身）");
            POINT cur{};
            GetCursorPos(&cur);
            SetCursorPos(center.x, center.y);
            Sleep(80);
            INPUT in{};
            in.type = INPUT_MOUSE;
            in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            SendInput(1, &in, sizeof(in));
            Sleep(60);
            in.mi.dwFlags = MOUSEEVENTF_LEFTUP;
            SendInput(1, &in, sizeof(in));
            Sleep(150);
            const HWND fg = GetForegroundWindow();
            SetCursorPos(cur.x, cur.y);
            std::printf("[verify] after real click: foreground=%p (glass=%p)\n", fg, gh);
            check(fg != gh, "AC7b: 真实点击后玻璃未抢占前台焦点");
            std::fflush(stdout);
        }});
        // AC8 层级稳定
        steps.push_back({300, [&] { glass.setFollowTarget(panelHwnd); }});
        steps.push_back({450, [&] {
            const HWND gh = reinterpret_cast<HWND>(glass.winId());
            const HWND above = GetWindow(gh, GW_HWNDPREV);   // Z 序中玻璃上方紧邻窗口
            std::printf("[verify] window directly above glass=%p (panel=%p)\n",
                        above, panelHwnd);
            check(above == panelHwnd, "AC8: 玻璃层级稳定（面板正下方）");
            std::fflush(stdout);
        }});
        // AC9 浸泡 30 秒
        steps.push_back({100, [&] {
            s_gdi0 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            s_user0 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
            s_soakStart = QDateTime::currentMSecsSinceEpoch();
            std::printf("[soak] start: GDI=%lu USER=%lu\n", s_gdi0, s_user0);
            std::fflush(stdout);
        }});
        steps.push_back({30000, [&] {
            const DWORD gdi1 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            const DWORD user1 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
            const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - s_soakStart;
            double fpsAvg = 0, bitltAvg = 0, guiAvg = 0;
            for (double v : fpsSamples) fpsAvg += v;
            for (double v : bitbltMsSamples) bitltAvg += v;
            for (double v : guiMsSamples) guiAvg += v;
            fpsAvg = fpsSamples.empty() ? 0 : fpsAvg / double(fpsSamples.size());
            bitltAvg = bitbltMsSamples.empty() ? 0 : bitltAvg / double(bitbltMsSamples.size());
            guiAvg = guiMsSamples.empty() ? 0 : guiAvg / double(guiMsSamples.size());
            std::printf("[soak] end (%lld ms): GDI %lu->%lu USER %lu->%lu\n", elapsed,
                        s_gdi0, gdi1, s_user0, user1);
            std::printf("[soak] fps avg=%.1f | worker BitBlt avg=%.2f ms | "
                        "GUI帧阻塞(上传+渲染) avg=%.2f ms | sampleFail=%d lastErr=%s\n",
                        fpsAvg, bitltAvg, guiAvg, sampleFailCount,
                        qUtf8Printable(lastSampleErr));
            check(gdi1 <= s_gdi0 + 50 && user1 <= s_user0 + 50,
                  "AC9a: GDI/USER 句柄无泄漏");
            check(fpsAvg >= 25.0, "AC9b: 帧率稳定（30fps 目标下平均 >=25）");
            // 采样对渲染帧的阻塞耗时 = GUI 线程上传+渲染（BitBlt 已异步化到工作线程）
            check(guiAvg < 15.0, "AC9c: 单帧采样对渲染的阻塞耗时 <15ms");
            check(sampleFailCount == 0, "AC9d: 浸泡期间无采样失败");
            std::fflush(stdout);
        }});
        // AC5e/5f 隐藏 / 显示
        steps.push_back({100, [&] { glass.stop(); }});
        steps.push_back({300, [&] {
            check(!IsWindowVisible(reinterpret_cast<HWND>(glass.winId())),
                  "AC5e: 玻璃可隐藏");
            std::fflush(stdout);
        }});
        steps.push_back({200, [&] { glass.start(30); }});
        steps.push_back({300, [&] {
            check(IsWindowVisible(reinterpret_cast<HWND>(glass.winId())),
                  "AC5f: 玻璃可重新显示");
            std::fflush(stdout);
        }});
        // 桌面证据截图（WDA 关闭期间外部 BitBlt 才能看到玻璃）
        steps.push_back({100, [&] { glass.setCaptureExcluded(false); }});
        steps.push_back({400, [&] {
            RECT g{}, p{};
            GetWindowRect(reinterpret_cast<HWND>(glass.winId()), &g);
            GetWindowRect(panelHwnd, &p);
            const QRect phys(QPoint(int(p.left) - 20, int(p.top) - 20),
                             QPoint(int(g.right) + 20, int(g.bottom) + 20));
            QImage shot;
            if (captureScreenRect(phys, shot))
                savePng(shot.convertToFormat(QImage::Format_RGBA8888),
                        kEvidenceDir + QStringLiteral("/desktop_with_glass.png"));
            glass.setCaptureExcluded(true);
        }});
        steps.push_back({300, [&] {
            std::printf("== Phase2 verify done: %d failure(s) ==\n", g_failures);
            std::fflush(stdout);
            timeEndPeriod(1);
            std::exit(g_failures == 0 ? 0 : 1);
        }});

        chainTimer.start(steps.front().delayMs);
        return app.exec();
    }

    // ---- 交互模式 ----
    panel.resize(380, 260);
    panel.show();
    status->setText(QStringLiteral("点击“启动玻璃”开始（跟随本面板正下方）\nGL 未初始化"));
    const int rc = app.exec();
    glass.stop();
    std::printf("interactive exit=%d\n", rc);
    return rc;
}
