// WGR - Writing Glass Realtime | GPL-3.0-or-later
// UI-4 独立 GlassRenderer 原型 Demo（不依赖 QML/生产代码）：
//   - 动态背景窗口 + GlassBackdropWindow 多区域实时 GPU 玻璃
//   - 隐藏隔离桌面上用窗口 DC 提供背景（仅测试路径）；生产代码保持屏幕 DC
//   - 自动产出深浅主题截图、实时帧差分、边缘能量对比、性能 CSV 与报告
#include <QApplication>
#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QScreen>
#include <QCommandLineParser>
#include <QDebug>
#include <QImage>
#include <QColor>
#include <QFont>
#include <QVector>
#include <QPointF>
#include <QThread>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <windows.h>
#include <psapi.h>

#include "GlassBackdropWindow.h"

namespace {

QString g_msgLogPath;
int g_warnCount = 0;
int g_critCount = 0;
QtMessageHandler g_prevHandler = nullptr;

void msgHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg) {
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
        ++g_warnCount;
        if (type != QtWarningMsg) ++g_critCount;
    }
    if (!g_msgLogPath.isEmpty()) {
        QFile f(g_msgLogPath);
        if (f.open(QIODevice::Append | QIODevice::Text)) {
            const char *lvl = type == QtDebugMsg ? "D" : type == QtInfoMsg ? "I"
                            : type == QtWarningMsg ? "W" : type == QtCriticalMsg ? "C" : "F";
            QTextStream(&f) << "[" << lvl << "] " << msg << "\n";
        }
    }
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        std::fprintf(stderr, "[qt %d] %s\n", int(type), msg.toUtf8().constData());
    Q_UNUSED(ctx)
    Q_UNUSED(g_prevHandler)
}

double nowMs() {
    LARGE_INTEGER f{}, t{};
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) * 1000.0 / double(f.QuadPart);
}

double workingSetMB() {
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return double(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    return 0.0;
}

double processCpuSeconds() {
    FILETIME c{}, e{}, k{}, u{};
    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return 0.0;
    auto toSec = [](const FILETIME &ft) {
        ULARGE_INTEGER v;
        v.LowPart = ft.dwLowDateTime;
        v.HighPart = ft.dwHighDateTime;
        return double(v.QuadPart) / 1e7;
    };
    return toSec(k) + toSec(u);
}

// 窗口 DC 采样（仅隔离测试）：返回屏幕物理坐标 rect 内的窗口像素
QImage captureWindowRegion(HWND hwnd, const QRect &physRect) {
    if (!hwnd || !IsWindow(hwnd) || physRect.width() <= 0 || physRect.height() <= 0)
        return QImage();
    RECT wr{};
    if (!GetWindowRect(hwnd, &wr)) return QImage();
    const int w = physRect.width(), h = physRect.height();
    HDC wdc = GetWindowDC(hwnd);
    if (!wdc) return QImage();
    HDC mem = CreateCompatibleDC(wdc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    QImage out;
    if (dib && bits && mem) {
        HGDIOBJ old = SelectObject(mem, dib);
        SetLastError(0);
        const BOOL ok = BitBlt(mem, 0, 0, w, h, wdc,
                               physRect.x() - wr.left, physRect.y() - wr.top, SRCCOPY);
        if (ok) {
            GdiFlush();
            out = QImage(reinterpret_cast<const uchar *>(bits), w, h, w * 4,
                         QImage::Format_RGB32).copy();
        } else {
            std::fprintf(stderr, "[demo] captureWindowRegion BitBlt failed gle=%lu\n",
                         GetLastError());
        }
        SelectObject(mem, old);
    }
    if (dib) DeleteObject(dib);
    if (mem) DeleteDC(mem);
    ReleaseDC(hwnd, wdc);
    return out;
}

struct RGBMean { double r = 0, g = 0, b = 0; };
RGBMean meanRGB(const QImage &img, const QRect &r) {
    RGBMean m;
    const QRect q = r.intersected(img.rect());
    if (q.isEmpty()) return m;
    const QImage im = img.convertToFormat(QImage::Format_RGB32);
    double sr = 0, sg = 0, sb = 0;
    for (int y = q.top(); y <= q.bottom(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(im.constScanLine(y));
        for (int x = q.left(); x <= q.right(); ++x) {
            const QRgb c = line[x];
            sr += qRed(c); sg += qGreen(c); sb += qBlue(c);
        }
    }
    const double n = double(q.width()) * double(q.height());
    m.r = sr / n; m.g = sg / n; m.b = sb / n;
    return m;
}

double meanAbsDiff(const QImage &a, const QImage &b, const QRect &r) {
    const QRect q = r.intersected(a.rect()).intersected(b.rect());
    if (q.isEmpty()) return -1.0;
    const QImage ia = a.convertToFormat(QImage::Format_RGB32);
    const QImage ib = b.convertToFormat(QImage::Format_RGB32);
    double sum = 0;
    for (int y = q.top(); y <= q.bottom(); ++y) {
        const QRgb *la = reinterpret_cast<const QRgb *>(ia.constScanLine(y));
        const QRgb *lb = reinterpret_cast<const QRgb *>(ib.constScanLine(y));
        for (int x = q.left(); x <= q.right(); ++x) {
            sum += std::abs(qRed(la[x]) - qRed(lb[x]));
            sum += std::abs(qGreen(la[x]) - qGreen(lb[x]));
            sum += std::abs(qBlue(la[x]) - qBlue(lb[x]));
        }
    }
    return sum / (double(q.width()) * double(q.height()) * 3.0);
}

// 平均绝对相邻像素梯度（衡量清晰/模糊程度）
double edgeEnergy(const QImage &img, const QRect &r) {
    const QRect q = r.intersected(img.rect()).adjusted(1, 1, -1, -1);
    if (q.width() < 3 || q.height() < 3) return -1.0;
    const QImage im = img.convertToFormat(QImage::Format_RGB32);
    double sum = 0;
    int n = 0;
    for (int y = q.top(); y <= q.bottom(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(im.constScanLine(y));
        for (int x = q.left(); x <= q.right(); ++x) {
            const QRgb c = line[x];
            const QRgb cxp = line[x + 1];
            const QRgb cyp = reinterpret_cast<const QRgb *>(im.constScanLine(y + 1))[x];
            const double l0 = 0.299 * qRed(c) + 0.587 * qGreen(c) + 0.114 * qBlue(c);
            const double lx = 0.299 * qRed(cxp) + 0.587 * qGreen(cxp) + 0.114 * qBlue(cxp);
            const double ly = 0.299 * qRed(cyp) + 0.587 * qGreen(cyp) + 0.114 * qBlue(cyp);
            sum += std::abs(lx - l0) + std::abs(ly - l0);
            n += 2;
        }
    }
    return n > 0 ? sum / n : -1.0;
}

int alphaAt(const QImage &fb, double logicalX, double logicalY, double logicalW, double logicalH) {
    if (fb.isNull() || logicalW <= 0 || logicalH <= 0) return -1;
    const double sx = fb.width() / logicalW;
    const double sy = fb.height() / logicalH;
    const int x = qBound(0, int(logicalX * sx), fb.width() - 1);
    const int y = qBound(0, int(logicalY * sy), fb.height() - 1);
    const QImage im = fb.convertToFormat(QImage::Format_RGBA8888);
    return im.pixelColor(x, y).alpha();
}

// 动态背景：渐变 + 移动光斑 + 滚动高反差棋盘/彩条（让模糊与实时背景变化可量化）
class PatternWindow : public QWidget {
public:
    PatternWindow() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::Window | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setFocusPolicy(Qt::NoFocus);
        if (QScreen *s = QGuiApplication::primaryScreen())
            setGeometry(s->geometry());
        buildCache();
        m_clock.start();
        m_timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this]() {
            ++m_tick;
            update();   // 事件驱动重绘，避免 repaint 阻塞主事件循环
        });
        m_timer.start(33);
    }
    int tick() const { return m_tick; }
    double paintMsAvg() const { return m_paintMsAvg; }
    int paintCount() const { return m_paintCount; }
    void stopAnim() { m_timer.stop(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QElapsedTimer bgp;
        bgp.start();
        if (m_base.size() != size())
            buildCache();
        const int W = width(), H = height();
        const double t = m_clock.elapsed() / 1000.0;
        const int hue = int(std::fmod(t * 22.0, 360.0));

        // 测试图案窗口只是 GPU 玻璃的对比背景（非产品代码）。
        // 实测全分辨率逐帧 QPainter（渐变+6 个大光斑+平铺棋盘+9 条半透明彩条）约 33ms/帧，
        // 单独占满 GUI 线程，直接压垮待测玻璃的帧率。改为：
        //   - buildCache() 一次性预渲染静态层（渐变/光斑/棋盘/标题/网格）到全尺寸 QPixmap；
        //   - 每帧只做整像素水平滚动贴图 + 9 条移动彩条 + 单行动态时间文字；
        // 仍保持高反差棋盘/彩条持续运动与真实像素变化，但 GUI 绘制负载降到数毫秒。
        QPainter p(this);
        const int scroll = int(std::fmod(t * 96.0, double(W))) % W;
        if (scroll <= 0)
            p.drawPixmap(0, 0, m_base);
        else {
            p.drawPixmap(0, 0, m_base, scroll, 0, W - scroll, H);
            p.drawPixmap(W - scroll, 0, m_base, 0, 0, scroll, H);
        }

        // 移动彩色竖条（9 条，半透明，色相随时间变化）
        for (int k = 0; k < 9; ++k) {
            const int bw = 34 + (k % 3) * 14;
            const int x = int(std::fmod(k * 190.0 + t * 120.0, double(W + 200))) - 100;
            QColor c = QColor::fromHsv((k * 40 + hue) % 360, 205, 250, 185);
            p.fillRect(QRect(x, int(H * 0.22), bw, int(H * 0.58)), c);
        }

        // 动态时间副标题（单行文字）
        QFont f = p.font();
        f.setPixelSize(20);
        p.setFont(f);
        p.setPen(QColor(255, 255, 255, 220));
        p.drawText(QRect(64, 120, W - 128, 32), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("t=%1s  tick=%2  滚动棋盘/彩条背景（玻璃区域应模糊且实时更新）")
                       .arg(t, 0, 'f', 2).arg(m_tick));
        p.end();

        const double ms = double(bgp.nsecsElapsed()) / 1e6;
        m_paintMsAvg = m_paintCount == 0 ? ms : m_paintMsAvg * 0.9 + ms * 0.1;
        ++m_paintCount;
    }

private:
    void buildCache() {
        // 52x52 棋盘（2x2 个 26px 格子）
        m_checker = QPixmap(52, 52);
        m_checker.fill(Qt::transparent);
        QPainter cp(&m_checker);
        const int cell = 26;
        for (int r = 0; r < 2; ++r)
            for (int c = 0; c < 2; ++c) {
                const bool white = ((r + c) & 1) == 0;
                cp.fillRect(c * cell, r * cell, cell, cell,
                            white ? QColor(245, 248, 252, 205) : QColor(14, 22, 34, 215));
            }
        cp.end();
        // 256x256 白色径向光斑
        m_spot = QPixmap(256, 256);
        m_spot.fill(Qt::transparent);
        QPainter sp(&m_spot);
        sp.setRenderHint(QPainter::Antialiasing, true);
        QRadialGradient rg(128, 128, 128);
        rg.setColorAt(0.0, QColor(255, 255, 255, 230));
        rg.setColorAt(0.55, QColor(180, 220, 255, 90));
        rg.setColorAt(1.0, QColor(255, 255, 255, 0));
        sp.fillRect(m_spot.rect(), rg);
        sp.end();
        // 标题栏缓存
        m_header = QPixmap(width(), 190);
        m_header.fill(Qt::transparent);
        QPainter hp(&m_header);
        hp.setRenderHint(QPainter::TextAntialiasing, true);
        hp.setPen(Qt::white);
        QFont f = hp.font();
        f.setPixelSize(44);
        f.setBold(true);
        hp.setFont(f);
        hp.drawText(QRect(60, 44, width() - 120, 70), Qt::AlignLeft | Qt::AlignVCenter,
                    QStringLiteral("WGR · Liquid Glass UI-4 GPU Demo"));
        f.setPixelSize(22);
        f.setBold(false);
        hp.setFont(f);
        hp.setPen(QColor(255, 255, 255, 225));
        hp.drawText(QRect(62, 156, width() - 124, 30), Qt::AlignLeft | Qt::AlignVCenter,
                    QStringLiteral("光影渐变 + 滚动高反差棋盘 + 彩色竖条：用于验证真实 GPU 模糊、折射与实时更新"));
        hp.end();

        // 一次性预渲染静态背景层（全分辨率）：
        // 对角渐变 + 6 个柔和光斑 + 高反差棋盘带 + 标题 + 网格
        m_base = QPixmap(width(), height());
        m_base.fill(Qt::black);
        QPainter bp(&m_base);
        const int W = width(), H = height();
        QLinearGradient g(0, 0, W, H);
        g.setColorAt(0.0, QColor::fromHsv(200, 170, 150));
        g.setColorAt(0.45, QColor::fromHsv(275, 150, 190));
        g.setColorAt(1.0, QColor::fromHsv(25, 175, 200));
        bp.fillRect(QRect(0, 0, W, H), g);
        bp.setRenderHint(QPainter::SmoothPixmapTransform, true);
        bp.setCompositionMode(QPainter::CompositionMode_Plus);
        for (int i = 0; i < 6; ++i) {
            const double px = W * (0.12 + 0.16 * i);
            const double py = H * (0.28 + 0.11 * (i % 3));
            const double rad = 200.0 + 55.0 * (i % 3);
            bp.setOpacity(0.75);
            bp.drawPixmap(QRectF(px - rad, py - rad, rad * 2, rad * 2), m_spot, m_spot.rect());
        }
        bp.setOpacity(1.0);
        bp.setCompositionMode(QPainter::CompositionMode_SourceOver);
        const QRect band(0, int(H * 0.18), W, int(H * 0.66));
        bp.save();
        bp.setClipRect(band);
        bp.drawTiledPixmap(band, m_checker);
        bp.restore();
        bp.drawPixmap(0, 0, m_header);
        bp.setPen(QPen(QColor(255, 255, 255, 34), 1));
        for (int x = 0; x < W; x += 96) bp.drawLine(x, 0, x, H);
        for (int y = 0; y < H; y += 96) bp.drawLine(0, y, W, y);
        bp.end();
    }

    QTimer m_timer;
    QElapsedTimer m_clock;
    int m_tick = 0;
    double m_paintMsAvg = 0.0;
    int m_paintCount = 0;
    QPixmap m_base;
    QPixmap m_checker;
    QPixmap m_spot;
    QPixmap m_header;
};

struct Snap {
    QImage fullBg;
    QImage fb;
    QImage composite;
    QImage crop;
    QRect glassScreenRect;   // 物理屏幕坐标
    bool valid = false;
};

} // namespace

int main(int argc, char *argv[]) {
    {
        QFile ef(QStringLiteral("D:/WGR-ScreenInk-ui4/release/ui4-demo/early.log"));
        if (ef.open(QIODevice::Append | QIODevice::Text)) {
            QTextStream(&ef) << "enter main, argc=" << argc << " args=";
            for (int i = 0; i < argc; ++i) QTextStream(&ef) << " [" << argv[i] << "]";
            QTextStream(&ef) << "\n";
        }
    }
    QApplication app(argc, argv);
    {
        QFile ef(QStringLiteral("D:/WGR-ScreenInk-ui4/release/ui4-demo/early.log"));
        if (ef.open(QIODevice::Append | QIODevice::Text)) QTextStream(&ef) << "after QApplication\n";
    }
    QApplication::setApplicationName(QStringLiteral("WGR UI-4 Glass Demo"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption(QCommandLineOption(QStringList() << "out", "output directory", "dir"));
    parser.addOption(QCommandLineOption(QStringList() << "seconds", "perf/stability seconds", "sec", "12"));
    parser.addOption(QCommandLineOption(QStringList() << "tag", "run tag prefix", "tag", "demo"));
    parser.addOption(QCommandLineOption(QStringList() << "capture",
                                        "backdrop capture path: auto|screen|window", "mode", "auto"));
    parser.process(app);
    {
        QFile ef(QStringLiteral("D:/WGR-ScreenInk-ui4/release/ui4-demo/early.log"));
        if (ef.open(QIODevice::Append | QIODevice::Text))
            QTextStream(&ef) << "parser done out=" << parser.value("out") << " sec=" << parser.value("seconds") << " tag=" << parser.value("tag") << "\n";
    }

    const QString outDirPath = parser.value("out");
    const int perfSeconds = qMax(3, parser.value("seconds").toInt());
    const QString tag = parser.value("tag");
    QDir().mkpath(outDirPath);
    const QString outDir = QDir(outDirPath).absolutePath();
    g_msgLogPath = QDir(outDir).filePath(QStringLiteral("qt_messages.log"));
    { QFile f(g_msgLogPath); f.open(QIODevice::WriteOnly | QIODevice::Truncate); }
    g_prevHandler = qInstallMessageHandler(msgHandler);

    QFile reportFile(QDir(outDir).filePath(QStringLiteral("%1_report.md").arg(tag)));
    reportFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
    QTextStream rep(&reportFile);

    auto logLine = [&](const QString &s) {
        rep << s << "\n";
        rep.flush();
    };

    logLine(QStringLiteral("# WGR UI-4 独立 GlassRenderer 原型运行报告 (%1)").arg(tag));
    logLine(QStringLiteral("- 时间: %1").arg(QDateTime::currentDateTime().toString(Qt::ISODate)));
    logLine(QStringLiteral("- 输出目录: %1").arg(outDir));
    logLine(QStringLiteral("- 背景动画: 动态渐变 + 移动光斑 + 滚动棋盘/彩条 30fps"));

    // 屏幕 DC 探测（隐藏隔离桌面预期失败；生产屏幕路径仍为 GetDC(NULL)）
    bool screenProbeOk = false;
    QString screenProbeErr;
    {
        // 仅做 GDI 屏幕 DC 可用性探测（不在此处初始化 DXGI 桌面复制；
        // DXGI 由玻璃采样线程按需惰性初始化，避免重复占用/释放 duplication）
        HDC sdc = ::GetDC(NULL);
        if (!sdc) {
            screenProbeErr = QStringLiteral("GetDC(NULL) failed GLE=%1").arg(::GetLastError());
        } else {
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = 64;
            bmi.bmiHeader.biHeight = -64;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void *bits = nullptr;
            HBITMAP bmp = ::CreateDIBSection(sdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (!bmp || !bits) {
                screenProbeErr = QStringLiteral("CreateDIBSection failed GLE=%1").arg(::GetLastError());
            } else {
                HDC mdc = ::CreateCompatibleDC(sdc);
                if (!mdc) {
                    screenProbeErr = QStringLiteral("CreateCompatibleDC failed GLE=%1").arg(::GetLastError());
                } else {
                    HGDIOBJ old = ::SelectObject(mdc, bmp);
                    if (::BitBlt(mdc, 0, 0, 64, 64, sdc, 0, 0, SRCCOPY | CAPTUREBLT))
                        screenProbeOk = true;
                    else
                        screenProbeErr = QStringLiteral("BitBlt failed GLE=%1").arg(::GetLastError());
                    ::SelectObject(mdc, old);
                    ::DeleteDC(mdc);
                }
                ::DeleteObject(bmp);
            }
            ::ReleaseDC(NULL, sdc);
        }
    }
    logLine(QStringLiteral("- 屏幕 DC 探测 (GetDC(NULL)+BitBlt): ok=%1 err=%2")
                .arg(screenProbeOk ? QStringLiteral("true") : QStringLiteral("false"),
                     screenProbeOk ? QStringLiteral("-") : screenProbeErr));
    const QString captureArg = parser.value("capture").trimmed().toLower();
    bool useScreenCapture = false;
    if (captureArg == QLatin1String("screen"))
        useScreenCapture = true;
    else if (captureArg == QLatin1String("window"))
        useScreenCapture = false;
    else
        useScreenCapture = screenProbeOk;   // auto：真实桌面走生产屏幕 DC，隐藏桌面回退窗口 DC 测试路径
    logLine(QStringLiteral("- 采样路径选择: %1（参数=%2；screen=生产 GetDC(NULL)+BitBlt，window=仅隔离测试 GetWindowDC）")
                .arg(useScreenCapture ? QStringLiteral("screen") : QStringLiteral("window"), captureArg));
    if (screenProbeOk) screenProbeErr.clear();

    PatternWindow bg;
    bg.show();
    QElapsedTimer spin;
    spin.start();
    while (spin.elapsed() < 150) app.processEvents();
    const HWND bgHwnd = reinterpret_cast<HWND>(bg.winId());
    RECT pr{};
    GetWindowRect(bgHwnd, &pr);
    if (useScreenCapture) {
        // 真实屏幕采样：背景动画窗口临时置顶（玻璃窗口稍后创建并位于其上方），
        // 确保屏幕 DC 在玻璃区域内捕获到可量化的动态测试图案而非桌面其他窗口。
        SetWindowPos(bgHwnd, HWND_TOPMOST, pr.left, pr.top,
                     pr.right - pr.left, pr.bottom - pr.top, SWP_NOACTIVATE);
    }
    logLine(QStringLiteral("- 背景窗口: hwnd=%1 rect=(%2,%3 %4x%5)")
                .arg(reinterpret_cast<quintptr>(bgHwnd), 0, 16).arg(pr.left).arg(pr.top)
                .arg(pr.right - pr.left).arg(pr.bottom - pr.top));

    // 玻璃窗口：680x320，含三个圆角区域（弹层 / 工具栏 pill / 页码 chip）
    const int gx = 620, gy = 330, gw = 680, gh = 320;
    GlassBackdropWindow glass;
    glass.setGeometry(gx, gy, gw, gh);
    glass.setWindowOpacity(1.0);
    glass.setFollowMode(GlassBackdropWindow::FollowMode::BelowWithGap); // 无 target → 顶层固定位置
    glass.setThemeDark(true);
    const QVector<GlassRegionLogical> regions = {
        GlassRegionLogical{QRectF(150, 10, 380, 204), 18.0, 1.0},
        GlassRegionLogical{QRectF(12, 238, 520, 64), 32.0, 1.0},
        GlassRegionLogical{QRectF(596, 248, 72, 44), 22.0, 1.0},
    };
    glass.setGlassRegions(regions);
    // 隔离桌面：背景采样切到窗口 DC（测试路径）；真实桌面/auto 保持 nullptr（生产屏幕 DC 路径）
    if (!useScreenCapture)
        glass.setCaptureWindow(bgHwnd);
    glass.start(30);

    // 预热
    const double tStart = nowMs();
    while (nowMs() - tStart < 1500) {
        app.processEvents();
        if (glass.glOk() && glass.backdropStats().sampleCount >= 12)
            break;
        Sleep(10);
    }
    for (int i = 0; i < 10; ++i) { app.processEvents(); Sleep(15); }

    const HWND glassHwnd = reinterpret_cast<HWND>(glass.winId());
    BackdropSource screenSnapSrc;
    screenSnapSrc.setAllowDxgi(false);   // 截图辅助采样走 GDI，避免与主采样线程争抢唯一的 DXGI duplication
    auto captureSnap = [&](const QString &prefix, bool saveDesktop) -> Snap {
        Snap s;
        RECT gr{};
        if (!GetWindowRect(glassHwnd, &gr)) return s;
        s.glassScreenRect = QRect(gr.left, gr.top, gr.right - gr.left, gr.bottom - gr.top);
        s.fb = glass.grabFramebuffer();
        if (useScreenCapture) {
            // 真实桌面：使用生产同款 GetDC(NULL)+BitBlt 屏幕 DC 抓取整个测试图案窗口区域
            const int sw = pr.right - pr.left, sh = pr.bottom - pr.top;
            if (!screenSnapSrc.ensureSize(sw, sh)) return s;
            QImage raw;
            if (!screenSnapSrc.grab(QPoint(pr.left, pr.top), raw, nullptr) || raw.isNull())
                return s;
            s.fullBg = raw;
        } else {
            s.fullBg = captureWindowRegion(bgHwnd, QRect(pr.left, pr.top, pr.right - pr.left, pr.bottom - pr.top));
        }
        if (s.fb.isNull() || s.fullBg.isNull()) return s;
        s.composite = s.fullBg.copy();
        {
            QPainter p(&s.composite);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(QPoint(s.glassScreenRect.x() - pr.left, s.glassScreenRect.y() - pr.top), s.fb);
        }
        const QRect local(s.glassScreenRect.x() - pr.left, s.glassScreenRect.y() - pr.top,
                          s.glassScreenRect.width(), s.glassScreenRect.height());
        const QRect cropRect = local.adjusted(-70, -70, 70, 70).intersected(s.composite.rect());
        s.crop = s.composite.copy(cropRect);
        s.fb.save(QDir(outDir).filePath(prefix + QStringLiteral("_fb.png")));
        if (saveDesktop) {
            s.composite.save(QDir(outDir).filePath(prefix + QStringLiteral("_desktop.png")));
            s.fullBg.save(QDir(outDir).filePath(prefix + QStringLiteral("_bg.png")));
        }
        s.crop.save(QDir(outDir).filePath(prefix + QStringLiteral("_crop.png")));
        s.valid = true;
        return s;
    };

    // 测试区域（玻璃逻辑像素 → fb 像素）
    const QRectF popupInteriorLogical(175, 35, 330, 155);
    const QRectF toolbarInteriorLogical(30, 250, 480, 40);
    auto scaleRect = [&](const Snap &s, const QRectF &lr) -> QRect {
        const double sx = double(s.fb.width()) / double(gw);
        const double sy = double(s.fb.height()) / double(gh);
        return QRect(int(lr.x() * sx), int(lr.y() * sy),
                     int(lr.width() * sx), int(lr.height() * sy));
    };
    auto bgRectForGlassLocal = [&](const Snap &s, const QRectF &lr) -> QRect {
        const int x = (s.glassScreenRect.x() - pr.left) + int(lr.x());
        const int y = (s.glassScreenRect.y() - pr.top) + int(lr.y());
        return QRect(x, y, int(lr.width()), int(lr.height()));
    };

    // 1) 深色区域模式 A
    Snap darkA = captureSnap(QStringLiteral("%1_dark_regions").arg(tag), true);
    const double tickA = bg.tick();
    logLine(QStringLiteral("- 截图 A（深色·三区域）: valid=%1 fb=%2x%3 tick=%4")
                .arg(darkA.valid).arg(darkA.fb.width()).arg(darkA.fb.height()).arg(tickA));

    // 等待背景动画推进 ~0.8s
    {
        const double w0 = nowMs();
        while (nowMs() - w0 < 800) { app.processEvents(); Sleep(10); }
    }
    Snap darkB = captureSnap(QStringLiteral("%1_dark_regions_B").arg(tag), false);
    const double tickB = bg.tick();

    // 2) 浅色主题
    glass.setThemeDark(false);
    {
        const double w0 = nowMs();
        while (nowMs() - w0 < 550) { app.processEvents(); Sleep(10); }
    }
    Snap light = captureSnap(QStringLiteral("%1_light_regions").arg(tag), true);

    // 3) 深色整窗单矩形（对照）
    glass.clearGlassRegions();
    glass.setThemeDark(true);
    {
        const double w0 = nowMs();
        while (nowMs() - w0 < 450) { app.processEvents(); Sleep(10); }
    }
    Snap fullWin = captureSnap(QStringLiteral("%1_dark_fullwindow").arg(tag), false);

    // 恢复三区域深色，进入性能/稳定性采样
    glass.setGlassRegions(regions);
    glass.setThemeDark(true);
    {
        const double w0 = nowMs();
        while (nowMs() - w0 < 450) { app.processEvents(); Sleep(10); }
    }

    // 计算指标
    const QRect piA = scaleRect(darkA, popupInteriorLogical);
    const QRect piB = scaleRect(darkB, popupInteriorLogical);
    const QRect piL = scaleRect(light, popupInteriorLogical);
    const QRect tiA = scaleRect(darkA, toolbarInteriorLogical);
    const QRect bgPiA = bgRectForGlassLocal(darkA, popupInteriorLogical);
    const QRect bgPiB = bgRectForGlassLocal(darkB, popupInteriorLogical);
    const RGBMean mA = darkA.valid ? meanRGB(darkA.fb, piA) : RGBMean{};
    const RGBMean mB = darkB.valid ? meanRGB(darkB.fb, piB) : RGBMean{};
    const RGBMean mL = light.valid ? meanRGB(light.fb, piL) : RGBMean{};
    const RGBMean mTool = darkA.valid ? meanRGB(darkA.fb, tiA) : RGBMean{};
    const double bgDiff = darkA.valid && darkB.valid
        ? meanAbsDiff(darkA.fullBg, darkB.fullBg, bgPiA.intersected(bgPiB)) : -1;
    const double glassDiff = darkA.valid && darkB.valid
        ? meanAbsDiff(darkA.fb, darkB.fb, piA.intersected(piB)) : -1;
    const double edgeRaw = darkA.valid
        ? edgeEnergy(darkA.fullBg, bgPiA) : -1;
    const double edgeGlass = darkA.valid
        ? edgeEnergy(darkA.fb, piA) : -1;
    const double edgeToolRaw = darkA.valid
        ? edgeEnergy(darkA.fullBg, bgRectForGlassLocal(darkA, toolbarInteriorLogical)) : -1;
    const double edgeToolGlass = darkA.valid
        ? edgeEnergy(darkA.fb, tiA) : -1;

    const int aPopupCenterA = darkA.valid ? alphaAt(darkA.fb, 340, 110, gw, gh) : -1;
    const int aToolbarCenter = darkA.valid ? alphaAt(darkA.fb, 270, 270, gw, gh) : -1;
    const int aChipCenter = darkA.valid ? alphaAt(darkA.fb, 632, 270, gw, gh) : -1;
    const int aGap = darkA.valid ? alphaAt(darkA.fb, 300, 224, gw, gh) : -1;
    const int aCorner = darkA.valid ? alphaAt(darkA.fb, 151, 11, gw, gh) : -1;
    const int aFullCenter = fullWin.valid ? alphaAt(fullWin.fb, 340, 160, gw, gh) : -1;

    const double lumaDark = 0.299 * mA.r + 0.587 * mA.g + 0.114 * mA.b;
    const double lumaLight = 0.299 * mL.r + 0.587 * mL.g + 0.114 * mL.b;

    // 重新在区域模式下抓一帧，检查本帧实际执行的合成区域数
    int regionCountRendered = -1;
    {
        glass.grabFramebuffer();
        regionCountRendered = glass.renderer().lastRegionCount();
    }
    const bool realSample = darkA.valid && glass.backdropStats().lastOk
        && glass.backdropStats().windowCapture == !useScreenCapture
        && glass.backdropStats().sampleCount > 0;
    const bool blurReduced = (edgeGlass >= 0 && edgeRaw > 0 && edgeGlass < edgeRaw * 0.55);
    const bool realtimeChanged = (glassDiff > 0.5 && bgDiff > 1.0);
    const bool themesDiffer = (lumaLight > lumaDark + 15.0);
    const bool alphaMaskOk = (aPopupCenterA > 240 && aToolbarCenter > 240 && aChipCenter > 240
                              && aGap < 8 && aCorner < 160 && aFullCenter > 240);

    // 4) 性能/稳定性采样
    const QString perfPath = QDir(outDir).filePath(QStringLiteral("%1_perf.csv").arg(tag));
    QFile perfFile(perfPath);
    perfFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
    QTextStream pc(&perfFile);
    pc << "t_ms,fps,paint_ms,upload_ms,sample_ms,avg_sample_ms,sample_ok,sample_count,window_capture,working_set_mb,cpu_pct,regions_last,"
          "blur_ms,composite_ms,rendered_frames,upload_count,blur_runs,blur_reuses,fbo_rebuilds,changed_count,unchanged_count\n";

    struct PerfStat {
        double t = 0, fps = 0, paint = 0, upload = 0, sample = 0, avgSample = 0;
        bool ok = false; quint64 count = 0; bool winCap = false; double ws = 0, cpu = 0;
        double blur = 0, composite = 0;
        quint64 frames = 0, uploads = 0, blurRuns = 0, blurReuses = 0, fbos = 0;
        quint64 changed = 0, unchanged = 0;
    };
    QVector<PerfStat> perf;
    const double perfStart = nowMs();
    double lastCpuSec = processCpuSeconds();
    double lastCpuMs = perfStart;
    const double wsStart = workingSetMB();
    const double cpuCount = double(QThread::idealThreadCount() > 0 ? QThread::idealThreadCount() : 1);
    quint64 lastCount = glass.backdropStats().sampleCount;
    double pollFail = 0, pollTotal = 0;
    double fpsMin = 1e9, fpsMax = 0, fpsSum = 0;
    int fpsN = 0, paintN = 0, uploadN = 0, sampleN = 0;

    double nextSample = perfStart + 100.0;
    while (nowMs() - perfStart < perfSeconds * 1000.0) {
        // 持续泵事件循环，让玻璃窗口 30Hz 定时器与背景动画按真实节奏运行
        app.processEvents(QEventLoop::AllEvents, 5);
        const double now = nowMs();
        if (now < nextSample) {
            Sleep(2);
            continue;
        }
        nextSample += 100.0;
        const double t = now - perfStart;
        BackdropSource::Stats st = glass.backdropStats();
        if (st.sampleCount != lastCount) {
            pollTotal += 1;
            if (!st.lastOk) pollFail += 1;
            lastCount = st.sampleCount;
        }
        const double cpuSec = processCpuSeconds();
        const double cpuNowMs = nowMs();
        const double cpuPct = (cpuNowMs > lastCpuMs)
            ? (cpuSec - lastCpuSec) * 1000.0 / (cpuNowMs - lastCpuMs) / cpuCount * 100.0 : 0.0;
        lastCpuSec = cpuSec;
        lastCpuMs = cpuNowMs;
        PerfStat ps;
        ps.t = t;
        ps.fps = glass.fps();
        ps.paint = glass.paintMsAvg();
        ps.upload = glass.uploadMsAvg();
        ps.sample = st.lastSampleMs;
        ps.avgSample = st.avgSampleMs;
        ps.ok = st.lastOk;
        ps.count = st.sampleCount;
        ps.winCap = st.windowCapture;
        ps.ws = workingSetMB();
        ps.cpu = cpuPct;
        ps.blur = glass.blurMsAvg();
        ps.composite = glass.compositeMsAvg();
        ps.frames = glass.renderedFrames();
        ps.uploads = glass.uploadCount();
        ps.blurRuns = glass.blurRunCount();
        ps.blurReuses = glass.blurReuseCount();
        ps.fbos = glass.fboRebuildCount();
        ps.changed = st.changedCount;
        ps.unchanged = st.unchangedCount;
        perf.push_back(ps);
        pc << QString::number(ps.t, 'f', 1) << ',' << QString::number(ps.fps, 'f', 2) << ','
           << QString::number(ps.paint, 'f', 3) << ',' << QString::number(ps.upload, 'f', 3) << ','
           << QString::number(ps.sample, 'f', 3) << ',' << QString::number(ps.avgSample, 'f', 3) << ','
           << (ps.ok ? 1 : 0) << ',' << ps.count << ',' << (ps.winCap ? 1 : 0) << ','
           << QString::number(ps.ws, 'f', 2) << ',' << QString::number(ps.cpu, 'f', 2) << ','
           << glass.renderer().lastRegionCount() << ','
           << QString::number(ps.blur, 'f', 3) << ',' << QString::number(ps.composite, 'f', 3) << ','
           << ps.frames << ',' << ps.uploads << ',' << ps.blurRuns << ',' << ps.blurReuses << ','
           << ps.fbos << ',' << ps.changed << ',' << ps.unchanged << '\n';
        pc.flush();
        if (t > 1500) {   // 跳过预热统计
            if (ps.fps > 0) { fpsMin = qMin(fpsMin, ps.fps); fpsMax = qMax(fpsMax, ps.fps); fpsSum += ps.fps; ++fpsN; }
            if (ps.paint > 0) { paintN++; }
            if (ps.upload >= 0) uploadN++;
            sampleN++;
        }
    }
    perfFile.close();

    double fpsAvg = fpsN > 0 ? fpsSum / fpsN : 0;
    double paintAvg = 0, uploadAvg = 0, sampleAvg = 0, wsEnd = 0, cpuAvg = 0;
    double blurAvg = 0, compAvg = 0;
    {
        double ps = 0, pu = 0, psa = 0, pws = 0, pcpu = 0, pbl = 0, pco = 0; int n = 0;
        for (const PerfStat &x : perf) {
            if (x.t > 1500) { ps += x.paint; pu += x.upload; psa += x.avgSample; pws += x.ws; pcpu += x.cpu;
                pbl += x.blur; pco += x.composite; ++n; }
        }
        if (n > 0) { paintAvg = ps / n; uploadAvg = pu / n; sampleAvg = psa / n; wsEnd = pws / n; cpuAvg = pcpu / n;
            blurAvg = pbl / n; compAvg = pco / n; }
    }
    const double wsDelta = wsEnd - wsStart;
    const double sampleOkRatio = pollTotal > 0 ? 1.0 - pollFail / pollTotal : 0.0;

    // 4b) 空闲与隐藏验证（UI-4.1）：
    //   (a) 背景动画停止、像素连续无变化 → 不应再上传纹理/重复模糊/重绘
    //   (b) 玻璃窗口隐藏（收起态）→ GUI 定时器停止、采样线程等待，不再 BitBlt / 渲染
    bg.stopAnim();
    {
        const double settle0 = nowMs();
        while (nowMs() - settle0 < 450) { app.processEvents(); Sleep(10); }
    }
    const quint64 idleFrame0 = glass.renderedFrames();
    const quint64 idleUp0 = glass.uploadCount();
    const quint64 idleBlur0 = glass.blurRunCount();
    const quint64 idleBlurReuse0 = glass.blurReuseCount();
    const BackdropSource::Stats idleSt0 = glass.backdropStats();
    {
        const double w0 = nowMs();
        while (nowMs() - w0 < 1800) { app.processEvents(); Sleep(10); }
    }
    const quint64 idleFrame1 = glass.renderedFrames();
    const quint64 idleUp1 = glass.uploadCount();
    const quint64 idleBlur1 = glass.blurRunCount();
    const BackdropSource::Stats idleSt1 = glass.backdropStats();
    const bool staticIdleOk = (idleFrame1 == idleFrame0) && (idleUp1 == idleUp0)
        && (idleBlur1 == idleBlur0) && (idleSt1.changedCount == idleSt0.changedCount);
    // 隐藏（收起）后：hideEvent 停止定时器、采样线程等待条件变量
    glass.hide();
    {
        const double settle0 = nowMs();
        while (nowMs() - settle0 < 200) { app.processEvents(); Sleep(10); }
    }
    const quint64 hidFrame0 = glass.renderedFrames();
    const BackdropSource::Stats hidSt0 = glass.backdropStats();
    {
        const double w0 = nowMs();
        while (nowMs() - w0 < 1200) { app.processEvents(); Sleep(10); }
    }
    const quint64 hidFrame1 = glass.renderedFrames();
    const BackdropSource::Stats hidSt1 = glass.backdropStats();
    const bool hiddenIdleOk = (hidFrame1 == hidFrame0) && (hidSt1.sampleCount == hidSt0.sampleCount);
    const bool idleOk = staticIdleOk && hiddenIdleOk;

    const bool perfOk = (fpsAvg >= 20.0 && paintAvg < 8.0 && sampleOkRatio >= 0.95);
    const bool stableOk = (wsDelta < 60.0 && g_critCount == 0);

    // 记录区域渲染计数（保持区域模式下已抓帧）
    const bool regionModeOk = (glass.regionCount() == 3 && regionCountRendered == 3);

    // 最终汇总
    logLine(QStringLiteral("- GL 就绪: ok=%1 info=%2").arg(glass.glOk()).arg(glass.glInfo()));
    logLine(QStringLiteral("- 采样路径: %1 windowCapture=%2 avgSampleMs=%6 dxgi=%7 backend=%8 fallback=%9 sampleCount=%3 lastOk=%4")
                .arg(useScreenCapture ? QStringLiteral("screen (生产 GetDC(NULL)+BitBlt)")
                                      : QStringLiteral("window (隔离测试 GetWindowDC)"))
                .arg(glass.backdropStats().windowCapture).arg(glass.backdropStats().sampleCount)
                .arg(glass.backdropStats().lastOk).arg(sampleAvg, 0, 'f', 3)
                .arg(glass.backdropStats().dxgiDuplication)
                .arg(glass.backdropStats().backend.isEmpty() ? QStringLiteral("-") : glass.backdropStats().backend)
                .arg(glass.backdropStats().fallbackReason.isEmpty() ? QStringLiteral("-") : glass.backdropStats().fallbackReason));
    logLine(QStringLiteral("- 测试背景自身绘制耗时（GUI 线程 QPainter 30Hz 全屏图案）: avg=%1ms paints=%2（仅测试负载，非产品代码）")
                .arg(bg.paintMsAvg(), 0, 'f', 2).arg(bg.paintCount()));
    logLine(QStringLiteral("- 阶段耗时/缓存: upload=%1ms blur=%2ms composite=%3ms | frames=%4 uploads=%5 blurRuns=%6 blurReuses=%7 fboRebuilds=%8 | samples changed=%9 unchanged=%10")
                .arg(uploadAvg, 0, 'f', 3).arg(blurAvg, 0, 'f', 3).arg(compAvg, 0, 'f', 3)
                .arg(glass.renderedFrames()).arg(glass.uploadCount()).arg(glass.blurRunCount())
                .arg(glass.blurReuseCount()).arg(glass.fboRebuildCount())
                .arg(glass.backdropStats().changedCount).arg(glass.backdropStats().unchangedCount));
    logLine(QStringLiteral("- 空闲/隐藏验证: 静态背景 1.8s frames %1→%2 uploads %3→%4 blurRuns %5→%6 changed %7→%8 (%9) | 隐藏 1.2s frames %10→%11 samples %12→%13 (%14)")
                .arg(idleFrame0).arg(idleFrame1).arg(idleUp0).arg(idleUp1).arg(idleBlur0).arg(idleBlur1)
                .arg(idleSt0.changedCount).arg(idleSt1.changedCount)
                .arg(staticIdleOk ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
                .arg(hidFrame0).arg(hidFrame1).arg(hidSt0.sampleCount).arg(hidSt1.sampleCount)
                .arg(hiddenIdleOk ? QStringLiteral("PASS") : QStringLiteral("FAIL")));
    logLine(QStringLiteral("- 区域模式: regionCount=%1 lastRegionCount=%2")
                .arg(glass.regionCount()).arg(regionCountRendered));
    logLine(QStringLiteral("- Alpha 掩码: popup=%1 toolbar=%2 chip=%3 gap=%4 corner=%5 fullwindow=%6")
                .arg(aPopupCenterA).arg(aToolbarCenter).arg(aChipCenter)
                .arg(aGap).arg(aCorner).arg(aFullCenter));
    logLine(QStringLiteral("- 帧间变化 (A→B, tick %1→%2): bgDiff=%3 glassDiff=%4")
                .arg(tickA).arg(tickB).arg(bgDiff, 0, 'f', 2).arg(glassDiff, 0, 'f', 2));
    logLine(QStringLiteral("- 边缘能量 (raw → glass): popup %1 → %2 (ratio=%3), toolbar %4 → %5 (ratio=%6)")
                .arg(edgeRaw, 0, 'f', 2).arg(edgeGlass, 0, 'f', 2)
                .arg(edgeRaw > 0 ? edgeGlass / edgeRaw : 0, 0, 'f', 3)
                .arg(edgeToolRaw, 0, 'f', 2).arg(edgeToolGlass, 0, 'f', 2)
                .arg(edgeToolRaw > 0 ? edgeToolGlass / edgeToolRaw : 0, 0, 'f', 3));
    logLine(QStringLiteral("- 主题均值 (popup 内部): darkRGB=(%1,%2,%3) luma=%4 | lightRGB=(%5,%6,%7) luma=%8")
                .arg(mA.r, 0, 'f', 1).arg(mA.g, 0, 'f', 1).arg(mA.b, 0, 'f', 1).arg(lumaDark, 0, 'f', 1)
                .arg(mL.r, 0, 'f', 1).arg(mL.g, 0, 'f', 1).arg(mL.b, 0, 'f', 1).arg(lumaLight, 0, 'f', 1));
    logLine(QStringLiteral("- 性能 (%1s 采样): fps avg=%2 min=%3 max=%4 | paintMs=%5 uploadMs=%6 sampleAvgMs=%7 | cpu=%8% | WS %9→%10MB (Δ%11)")
                .arg(perfSeconds).arg(fpsAvg, 0, 'f', 2).arg(fpsMin, 0, 'f', 2).arg(fpsMax, 0, 'f', 2)
                .arg(paintAvg, 0, 'f', 3).arg(uploadAvg, 0, 'f', 3).arg(sampleAvg, 0, 'f', 3)
                .arg(cpuAvg, 0, 'f', 1).arg(wsStart, 0, 'f', 1).arg(wsEnd, 0, 'f', 1).arg(wsDelta, 0, 'f', 1));
    logLine(QStringLiteral("- 帧率口径：fps 为实际 paintGL 完成帧数 / 1s 窗口；sampleCount 为后台捕获尝试次数（含无变化探测）"));
    logLine(QStringLiteral("- Qt 消息: warnings=%1 critical/fatal=%2 (详见 qt_messages.log)").arg(g_warnCount).arg(g_critCount));
    logLine(QStringLiteral("## 判定"));
    logLine(QStringLiteral("- GL 3.3 初始化: %1").arg(glass.glOk() ? "已验证-PASS" : "FAIL"));
    logLine(QStringLiteral("- 真实背景采样成功（%1）: %2").arg(useScreenCapture ? "屏幕 DC" : "窗口 DC", realSample ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 真实模糊（边缘能量显著下降）: %1").arg(blurReduced ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 实时背景变化（帧间差分）: %1").arg(realtimeChanged ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 深浅主题差异: %1").arg(themesDiffer ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 区域 Alpha 掩码/圆角/整窗: %1").arg(alphaMaskOk ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 多区域合成 (3 区域): %1").arg(regionModeOk ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 性能门槛 (fps>=20, paint<8ms, sampleOk>=95%): %1").arg(perfOk ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 稳定性 (WS 漂移<60MB, 无 critical): %1").arg(stableOk ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 空闲去重/收起停止渲染: %1").arg(idleOk ? "PASS" : "FAIL"));
    logLine(QStringLiteral("- 屏幕 DC 探测（隐藏桌面应失败）: %1 %2")
                .arg(screenProbeOk ? "ok" : "failed", screenProbeErr));
    rep.flush();
    reportFile.close();

    const bool allOk = glass.glOk() && realSample && blurReduced && realtimeChanged
        && themesDiffer && alphaMaskOk && regionModeOk && perfOk && stableOk && idleOk;
    std::fprintf(stderr, "[demo] ALL_OK=%d report=%s\n", allOk ? 1 : 0,
                 QDir(outDir).filePath(QStringLiteral("%1_report.md").arg(tag)).toUtf8().constData());
    std::fflush(stderr);

    glass.stop();
    glass.releaseGlResources();
    bg.stopAnim();
    bg.hide();
        qInstallMessageHandler(g_prevHandler);
    return allOk ? 0 : 2;
}