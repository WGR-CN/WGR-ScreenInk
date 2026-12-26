// WGR UI-4 环境探测：隔离桌面 GPU 玻璃能否初始化、采样与呈现
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QScreen>
#include <QSurfaceFormat>
#include <QTextStream>
#include <QTimer>
#include <QWidget>
#include <cstdio>

#include "../../src/glass/GlassBackdropWindow.h"
#include "../../src/glass/GlassConfig.h"
#include "../../src/glass/BackdropSource.h"

static QFile *g_logFile = nullptr;
static void logLine(const QString &s) {
    std::printf("%s\n", qUtf8Printable(s));
    std::fflush(stdout);
    if (g_logFile) {
        g_logFile->write(s.toUtf8());
        g_logFile->write("\n");
        g_logFile->flush();
    }
}

static void pump(int ms) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

class PatternWindow : public QWidget {
public:
    PatternWindow() {
        setWindowFlags(Qt::FramelessWindowHint | Qt::Tool);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setFocusPolicy(Qt::NoFocus);
        setGeometry(200, 250, 640, 220);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        for (int x = 0; x < width(); x += 32) {
            QColor c = QColor::fromHsv((x * 2) % 360, 220, 235);
            p.fillRect(x, 0, 32, height(), c);
        }
        p.fillRect(width() / 4, height() / 4, width() / 2, height() / 2, QColor(255, 255, 255));
        p.setPen(Qt::black);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("WGR UI-4 PATTERN"));
    }
};

static bool captureScreenRect(const QRect &phys, QImage &out, DWORD *gle) {
    const int w = phys.width(), h = phys.height();
    if (w <= 0 || h <= 0) return false;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) { if (gle) *gle = GetLastError(); return false; }
    HDC mem = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(mem, dib);
    HDC screen = GetDC(nullptr);
    logLine(QStringLiteral("captureScreenRect screenDC=%1 memDC=%2 phys=%3x%4")
                .arg(reinterpret_cast<quintptr>(screen), 0, 16)
                .arg(reinterpret_cast<quintptr>(mem), 0, 16).arg(w).arg(h));
    const BOOL ok = BitBlt(mem, 0, 0, w, h, screen, phys.x(), phys.y(), SRCCOPY);
    if (!ok && gle) *gle = GetLastError();
    ReleaseDC(nullptr, screen);
    if (ok) out = QImage(reinterpret_cast<const uchar *>(bits), w, h, w * 4, QImage::Format_RGB32).copy();
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(dib);
    return ok != FALSE;
}

static double meanLum(const QImage &img) {
    if (img.isNull()) return -1;
    const QImage a = img.convertToFormat(QImage::Format_RGB32);
    double sum = 0;
    const int step = 8;
    int n = 0;
    for (int y = 0; y < a.height(); y += step)
        for (int x = 0; x < a.width(); x += step) {
            QRgb p = a.pixel(x, y);
            sum += 0.2126 * qRed(p) + 0.7152 * qGreen(p) + 0.0722 * qBlue(p);
            ++n;
        }
    return n ? sum / n : -1;
}

int main(int argc, char **argv) {
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(fmt);
    QApplication app(argc, argv);
    const QString outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("D:/WGR-ScreenInk-ui4/release/ui4-probe");
    QDir().mkpath(outDir);
    g_logFile = new QFile(QDir(outDir).filePath("probe.log"));
    g_logFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
    logLine(QStringLiteral("metrics screen=%1x%2 virt=%3x%4")
                .arg(GetSystemMetrics(SM_CXSCREEN)).arg(GetSystemMetrics(SM_CYSCREEN))
                .arg(GetSystemMetrics(SM_CXVIRTUALSCREEN)).arg(GetSystemMetrics(SM_CYVIRTUALSCREEN)));
    logLine(QStringLiteral("qt screens=%1 primary=%2")
                .arg(QGuiApplication::screens().size())
                .arg(QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry().size().width() : 0));

    PatternWindow pattern;
    pattern.show();
    SetWindowPos(reinterpret_cast<HWND>(pattern.winId()), HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    pump(300);

    GlassBackdropWindow glass;
    GlassConfig cfg;
    cfg.clamp();
    glass.renderer().setConfig(cfg);
    QString glInfo;
    bool glOk = false;
    QObject::connect(&glass, &GlassBackdropWindow::glReady, [&](bool ok, const QString &info) {
        glOk = ok; glInfo = info;
        logLine(QStringLiteral("GL_READY ok=%1 info=%2").arg(int(ok)).arg(info));
    });
    QObject::connect(&glass, &GlassBackdropWindow::statsUpdated,
                     [&](double fps, double sampleMs, bool ok, const QString &err) {
        logLine(QStringLiteral("STATSUPD fps=%1 sampleMs=%2 ok=%3 err=%4")
                    .arg(fps, 0, 'f', 2).arg(sampleMs, 0, 'f', 2).arg(int(ok)).arg(err));
    });
    glass.setGeometry(200, 250, 640, 220);
    glass.start(30);
    SetWindowPos(reinterpret_cast<HWND>(glass.winId()), HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    pump(1500);

    const auto st = glass.backdropStats();
    logLine(QStringLiteral("STATS glOk=%1 gl=%2 fps=%3 sampleCount=%4 sampleOk=%5 sampleMs=%6 avgMs=%7 "
                           "sampleWH=%8x%9 uploadMs=%10 paintMs=%11")
                .arg(int(glass.glOk())).arg(glass.glInfo()).arg(glass.fps(), 0, 'f', 2)
                .arg((unsigned long long)st.sampleCount).arg(int(st.lastOk)).arg(st.lastSampleMs, 0, 'f', 2)
                .arg(st.avgSampleMs, 0, 'f', 2).arg(st.w).arg(st.h)
                .arg(glass.uploadMsAvg(), 0, 'f', 2).arg(glass.paintMsAvg(), 0, 'f', 2));
    logLine(QStringLiteral("STATS_LASTERR=%1").arg(st.lastError));

    QImage fb = glass.grabFramebuffer();
    fb.save(QDir(outDir).filePath("probe_glass_fb.png"));
    DWORD gle = 0;
    QImage scr;
    const bool capOk = captureScreenRect(QRect(200, 250, 640, 220), scr, &gle);
    if (capOk) scr.save(QDir(outDir).filePath("probe_screen.png"));
    logLine(QStringLiteral("CAPTURE ok=%1 gle=%2").arg(int(capOk)).arg(gle));
    logLine(QStringLiteral("FB %1x%2 meanLum=%3 px0=%4 | SCREEN %5x%6 meanLum=%7")
                .arg(fb.width()).arg(fb.height()).arg(meanLum(fb), 0, 'f', 1)
                .arg(fb.isNull() || fb.width() == 0 ? QStringLiteral("null")
                                                    : QColor(fb.pixel(fb.width()/2, fb.height()/2)).name())
                .arg(scr.width()).arg(scr.height()).arg(meanLum(scr), 0, 'f', 1));
    QImage qgrab = QGuiApplication::primaryScreen()
                       ? QGuiApplication::primaryScreen()->grabWindow(0).toImage() : QImage();
    logLine(QStringLiteral("QScreenGrab %1x%2 meanLum=%3")
                .arg(qgrab.width()).arg(qgrab.height()).arg(meanLum(qgrab), 0, 'f', 1));
    // 尝试窗口级捕获：GetWindowDC + BitBlt / PrintWindow
    {
        const HWND ph = reinterpret_cast<HWND>(pattern.winId());
        RECT pr{};
        GetWindowRect(ph, &pr);
        const int w = int(pr.right - pr.left), h = int(pr.bottom - pr.top);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void *bits = nullptr;
        HBITMAP dib = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HDC mem = CreateCompatibleDC(nullptr);
        HGDIOBJ old = SelectObject(mem, dib);
        HDC wdc = GetWindowDC(ph);
        const BOOL b1 = BitBlt(mem, 0, 0, w, h, wdc, 0, 0, SRCCOPY);
        const DWORD g1 = b1 ? 0 : GetLastError();
        ReleaseDC(ph, wdc);
        QImage winDcImg;
        if (b1) winDcImg = QImage(reinterpret_cast<const uchar *>(bits), w, h, w * 4, QImage::Format_RGB32).copy();
        SetRectEmpty(&pr); // placeholder
        // 清空后 PrintWindow
        memset(bits, 0, size_t(w) * size_t(h) * 4);
        const BOOL b2 = PrintWindow(ph, mem, PW_RENDERFULLCONTENT);
        const DWORD g2 = b2 ? 0 : GetLastError();
        QImage pwImg;
        if (b2) pwImg = QImage(reinterpret_cast<const uchar *>(bits), w, h, w * 4, QImage::Format_RGB32).copy();
        logLine(QStringLiteral("WINCAP %1x%2 GetWindowDC_BitBlt=%3 gle=%4 lum=%5 | PrintWindow=%6 gle=%7 lum=%8")
                    .arg(w).arg(h).arg(int(b1)).arg(g1).arg(meanLum(winDcImg), 0, 'f', 1)
                    .arg(int(b2)).arg(g2).arg(meanLum(pwImg), 0, 'f', 1));
        if (!winDcImg.isNull()) winDcImg.save(QDir(outDir).filePath("probe_windc.png"));
        if (!pwImg.isNull()) pwImg.save(QDir(outDir).filePath("probe_printwindow.png"));
        SelectObject(mem, old);
        DeleteDC(mem);
        DeleteObject(dib);
    }
    glass.stop();
    pattern.hide();
    g_logFile->close();
    return glOk ? 0 : 2;
}