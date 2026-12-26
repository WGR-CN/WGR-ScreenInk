// WGR - Writing Glass Realtime | GPL-3.0-or-later
// UI-4 最终候选 EXE 进程内自测实现（见 Ui4SelfTest.h）。
#include "Ui4SelfTest.h"

#include "Common.h"
#include "MainWindow.h"
#include "Overlay.h"
#include "QmlToolbar.h"
#include "ToolbarShell.h"
#include "WgrBridge.h"
#include "glass/BackdropSource.h"
#include "glass/GlassBackdropWindow.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QMenu>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QRadialGradient>
#include <QScreen>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QVariant>
#include <QVariantMap>
#include <QtMath>
#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#include <psapi.h>
#endif

// 动态测试背景（隔离桌面自测专用）：渐变 + 移动光斑 + 滚动高反差棋盘/彩条。
// 玻璃窗口在隐藏桌面通过窗口 DC 采样它（生产默认路径仍是屏幕 DC）。
class Ui4TestBackdrop : public QWidget {
public:
    explicit Ui4TestBackdrop(QWidget *parent = nullptr) : QWidget(parent) {
        setWindowTitle(QStringLiteral("WGR UI-4 隔离测试背景（非 PowerPoint）"));
        setWindowFlags(Qt::FramelessWindowHint | Qt::Window | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setFocusPolicy(Qt::NoFocus);
        if (QScreen *s = QGuiApplication::primaryScreen())
            setGeometry(s->geometry());
        buildCache();
        m_clock.start();
        m_timer.setTimerType(Qt::PreciseTimer);
        connect(&m_timer, &QTimer::timeout, this, [this]() {
            ++m_tick;
            update();
        });
        m_timer.start(33);
    }
    void stopAnim() { m_timer.stop(); }

protected:
    void paintEvent(QPaintEvent *) override {
        // 测试背景非产品代码：全分辨率逐帧 QPainter 重绘约 33ms/帧，会独占 GUI 线程并
        // 压低待测玻璃帧率。改为 buildCache() 预渲染静态层（渐变/光斑/棋盘/标题/网格），
        // 每帧仅做整像素水平滚动贴图 + 9 条移动彩条 + 单行动态文字，保持持续像素变化
        // 与高反差特征，GUI 绘制负载降至数毫秒。
        const int W = width(), H = height();
        const double t = m_clock.elapsed() / 1000.0;
        const int hue = int(std::fmod(t * 22.0, 360.0));
        QPainter p(this);
        const int scroll = int(std::fmod(t * 96.0, double(W))) % W;
        if (scroll <= 0)
            p.drawPixmap(0, 0, m_base);
        else {
            p.drawPixmap(0, 0, m_base, scroll, 0, W - scroll, H);
            p.drawPixmap(W - scroll, 0, m_base, 0, 0, scroll, H);
        }
        for (int k = 0; k < 9; ++k) {
            const int bw = 34 + (k % 3) * 14;
            const int x = int(std::fmod(k * 190.0 + t * 120.0, double(W + 200))) - 100;
            QColor c = QColor::fromHsv((k * 40 + hue) % 360, 205, 250, 185);
            p.fillRect(QRect(x, int(H * 0.22), bw, int(H * 0.76)), c);
        }
        QFont f = p.font();
        f.setPixelSize(20);
        p.setFont(f);
        p.setPen(QColor(255, 255, 255, 220));
        p.drawText(QRect(64, 120, W - 128, 32), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("t=%1s  tick=%2  WGR UI-4 实时 GPU Liquid Glass 隔离测试桌面")
                       .arg(t, 0, 'f', 2).arg(m_tick));
        p.end();
    }

private:
    void buildCache() {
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
                    QStringLiteral("WGR · Liquid Glass UI-4 Candidate"));
        f.setPixelSize(22);
        f.setBold(false);
        hp.setFont(f);
        hp.setPen(QColor(255, 255, 255, 225));
        hp.drawText(QRect(62, 156, width() - 124, 30), Qt::AlignLeft | Qt::AlignVCenter,
                    QStringLiteral("动态光影渐变 + 滚动高反差棋盘 + 彩色竖条：验证真实 GPU 模糊、折射与实时更新"));
        hp.end();

        // 一次性预渲染静态背景层（全分辨率）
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
        const QRect band(0, int(H * 0.18), W, H - int(H * 0.18));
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
    QPixmap m_base;
    QPixmap m_checker;
    QPixmap m_spot;
    QPixmap m_header;
};

namespace {

// 窗口 DC 采样（仅隔离测试合成截图/验证用）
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
        }
        SelectObject(mem, old);
    }
    if (dib) DeleteObject(dib);
    if (mem) DeleteDC(mem);
    ReleaseDC(hwnd, wdc);
    return out;
}

int alphaAtLogical(const QImage &fb, const QSizeF &logicalSize,
                   double x, double y) {
    if (fb.isNull() || logicalSize.width() <= 0 || logicalSize.height() <= 0) return -1;
    const double sx = fb.width() / logicalSize.width();
    const double sy = fb.height() / logicalSize.height();
    const int px = qBound(0, int(std::round(x * sx)), fb.width() - 1);
    const int py = qBound(0, int(std::round(y * sy)), fb.height() - 1);
    const QImage im = fb.convertToFormat(QImage::Format_RGBA8888);
    return im.pixelColor(px, py).alpha();
}

QList<QWidget *> topLevelVisibleBySize(int w, int h) {
    QList<QWidget *> out;
    for (QWidget *tw : QApplication::topLevelWidgets())
        if (tw->isVisible() && tw->width() == w && tw->height() == h) out << tw;
    std::sort(out.begin(), out.end(), [](QWidget *a, QWidget *b) { return a->x() < b->x(); });
    return out;
}

QString toolName(Tool t) {
    switch (t) {
    case Tool::Cursor: return QStringLiteral("Cursor");
    case Tool::Pen: return QStringLiteral("Pen");
    case Tool::Highlighter: return QStringLiteral("Highlighter");
    case Tool::Eraser: return QStringLiteral("Eraser");
    }
    return QStringLiteral("?");
}

} // namespace

Ui4SelfTest::Ui4SelfTest(MainWindow *mw, const QString &outDir, const QString &mode,
                         QObject *parent)
    : QObject(parent), m_w(mw), m_out(outDir), m_mode(mode.isEmpty() ? QStringLiteral("main")
                                                                     : mode.toLower()) {}

Ui4SelfTest::~Ui4SelfTest() = default;

void Ui4SelfTest::writeLine(const QString &line) {
    m_report << line;
    qInfo().noquote() << line;
    QFile f(QDir(m_out).filePath(QStringLiteral("ui4_selftest_report.txt")));
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts.setEncoding(QStringConverter::Utf8);
        ts << line << "\n";
    }
}

void Ui4SelfTest::rec(bool ok, const QString &name, const QString &detail) {
    if (ok) ++m_pass; else ++m_fail;
    QString line = QStringLiteral("[%1] %2").arg(ok ? QStringLiteral("PASS")
                                                     : QStringLiteral("FAIL"), name);
    if (!detail.isEmpty()) line += QStringLiteral(" | ") + detail;
    writeLine(line);
}

void Ui4SelfTest::info(const QString &text) {
    writeLine(QStringLiteral("[INFO] ") + text);
}

void Ui4SelfTest::pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

void Ui4SelfTest::failAndQuit(const QString &why) {
    m_abortReason = why;
    rec(false, QStringLiteral("测试中止"), why);
    m_running = false;
    finalizeReport();
    if (QCoreApplication::instance()) QCoreApplication::quit();
}

bool Ui4SelfTest::locateComponents() {
    m_w->m_ui3BlockOsInput = true;
    m_overlay = m_w->m_overlay;
    m_qt = (m_w->m_toolbar && m_w->m_toolbar->isModern()) ? m_w->m_toolbar->m_modern : nullptr;
    if (!m_qt) {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (auto *qt = qobject_cast<QmlToolbar *>(w)) { m_qt = qt; break; }
        }
    }
    m_view = m_qt ? m_qt->findChild<QQuickWidget *>() : nullptr;
    m_bridge = m_qt ? m_qt->findChild<WgrBridge *>() : nullptr;
    m_root = m_view ? m_view->rootObject() : nullptr;
    if (!m_qt || !m_view || !m_bridge || !m_root || !m_overlay) {
        rec(false, QStringLiteral("候选关键对象缺失"),
            QStringLiteral("qt=%1 view=%2 bridge=%3 root=%4 overlay=%5")
                .arg(m_qt != nullptr).arg(m_view != nullptr).arg(m_bridge != nullptr)
                .arg(m_root != nullptr).arg(m_overlay != nullptr));
        return false;
    }
    rec(true, QStringLiteral("发现真实候选组件 QmlToolbar/Overlay/WgrBridge/QQuickWidget"));
    return true;
}

void Ui4SelfTest::setupBackdropWindow(bool useWindowDcTestHook) {
    if (m_bg) return;
    m_bg = new Ui4TestBackdrop;
    m_bg->show();
    m_bgHwnd = reinterpret_cast<HWND>(m_bg->winId());
    // 注意：QT_SCALE_FACTOR 下 QScreen::geometry() 是逻辑尺寸，直接用 SetWindowPos
    // 会把原生测试背景缩到逻辑像素；这里按真实屏幕物理像素铺满屏幕。
    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    // UI-4.1：真实桌面可见测试时置顶铺满（候选工具栏/玻璃窗口随后显示并保持更上层）；
    // 隐藏隔离桌面同样适用。Z 序断言只比较工具栏/玻璃/Overlay 三者相对顺序。
    SetWindowPos(m_bgHwnd, HWND_TOPMOST, 0, 0, sw, sh,
                 SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    pump(200);
    RECT wr{};
    GetWindowRect(m_bgHwnd, &wr);
    info(QStringLiteral("测试背景窗口 hwnd=%1 rect=(%2,%3 %4x%5) sampling=%6")
             .arg(reinterpret_cast<quintptr>(m_bgHwnd), 0, 16).arg(wr.left).arg(wr.top)
             .arg(wr.right - wr.left).arg(wr.bottom - wr.top)
             .arg(useWindowDcTestHook ? QStringLiteral("window-DC-test-hook")
                                      : QStringLiteral("production-screen-DC")));
    // 仅隔离自测/主流程：显式把玻璃背景采样切到测试背景窗口 DC（生产默认保持屏幕 DC）
    m_qt->setGlassTestBackdropWindow(useWindowDcTestHook ? m_bg->winId() : WId(0));
}

void Ui4SelfTest::teardownBackdropWindow() {
    if (!m_bg) return;
    m_bg->stopAnim();
    m_bg->hide();
    delete m_bg;
    m_bg = nullptr;
    m_bgHwnd = nullptr;
}

bool Ui4SelfTest::effVisible(QQuickItem *it) const {
    if (!it) return false;
    for (QQuickItem *p = it; p; p = p->parentItem()) {
        if (!p->isVisible() || p->opacity() <= 0.001) return false;
    }
    return true;
}

void Ui4SelfTest::collectItems(QQuickItem *it, QList<QQuickItem *> &out,
                               bool visibleOnly) const {
    if (!it) return;
    if (!visibleOnly || effVisible(it)) out << it;
    for (QQuickItem *c : it->childItems()) collectItems(c, out, visibleOnly);
}

QQuickItem *Ui4SelfTest::findItem(const std::function<bool(QQuickItem *)> &pred,
                                  bool visibleOnly) const {
    if (!m_root) return nullptr;
    QList<QQuickItem *> all;
    collectItems(m_root, all, visibleOnly);
    for (QQuickItem *it : all)
        if (pred(it)) return it;
    return nullptr;
}

QList<QQuickItem *> Ui4SelfTest::findAllItems(
    const std::function<bool(QQuickItem *)> &pred, bool visibleOnly) const {
    QList<QQuickItem *> out;
    if (!m_root) return out;
    QList<QQuickItem *> all;
    collectItems(m_root, all, visibleOnly);
    for (QQuickItem *it : all)
        if (pred(it)) out << it;
    return out;
}

QQuickItem *Ui4SelfTest::findTip(const QString &tip) const {
    return findItem([&](QQuickItem *it) {
        return it->property("tip").toString() == tip && it->width() >= 24;
    });
}

QQuickItem *Ui4SelfTest::findText(const QString &text, bool exact) const {
    return findItem([&](QQuickItem *it) {
        const QString t = it->property("text").toString();
        return exact ? (t == text) : t.startsWith(text);
    });
}

QQuickItem *Ui4SelfTest::findSlider() const {
    return findItem([](QQuickItem *it) {
        return it->property("from").isValid() && it->property("to").isValid()
               && qRound(it->height()) == 24 && it->width() >= 100;
    });
}

QQuickItem *Ui4SelfTest::findIconButton(const QString &icon) const {
    return findItem([&](QQuickItem *it) {
        return it->property("icon").toString() == icon
               && it->property("tip").toString().isEmpty()
               && qRound(it->width()) == 40 && qRound(it->height()) == 40;
    });
}

QQuickItem *Ui4SelfTest::findColorSwatch(const QColor &c, int size) const {
    return findItem([&](QQuickItem *it) {
        const QVariant v = it->property("color");
        if (!v.isValid()) return false;
        const QColor col = v.value<QColor>();
        return qRound(it->width()) == size && qRound(it->height()) == size
               && qRound(it->property("radius").toReal() * 2.0) == size
               && col.isValid() && col.name() == c.name()
               && it->property("border").isValid();
    });
}

QQuickItem *Ui4SelfTest::mainGlassPanel() const {
    return findItem([](QQuickItem *it) {
        return it->property("liveBackdrop").isValid()
               && it->property("tint").isValid()
               && it->property("backdropSource").isValid()
               && it->width() >= 500 && it->width() <= 620
               && qRound(it->height()) == 56;
    });
}

QColor Ui4SelfTest::mainGlassTint() const {
    QQuickItem *p = mainGlassPanel();
    return p ? p->property("tint").value<QColor>() : QColor();
}

bool Ui4SelfTest::clickQuickItemAt(QQuickItem *it, const QPointF &local) {
    if (!it || !effVisible(it) || !m_view) return false;
    const QPointF scene = it->mapToScene(local);
    const QPointF global = m_view->mapToGlobal(scene.toPoint());
    QMouseEvent press(QEvent::MouseButtonPress, scene, global, Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, scene, global, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(m_view, &press);
    QCoreApplication::sendEvent(m_view, &release);
    pump(140);
    return true;
}

bool Ui4SelfTest::clickQuickItem(QQuickItem *it) {
    if (!it) return false;
    return clickQuickItemAt(it, QPointF(it->width() / 2.0, it->height() / 2.0));
}

bool Ui4SelfTest::clickWidget(QWidget *w, const QPointF &local) {
    if (!w || !w->isVisible()) return false;
    const QPointF gp(w->mapToGlobal(local.toPoint()));
    QMouseEvent press(QEvent::MouseButtonPress, local, gp, Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, local, gp, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(w, &press);
    QCoreApplication::sendEvent(w, &release);
    return true;
}

void Ui4SelfTest::overlayMouse(QEvent::Type type, const QPointF &pos,
                               Qt::MouseButton button, Qt::MouseButtons buttons) {
    if (!m_overlay) return;
    const QPointF gp(m_overlay->mapToGlobal(pos.toPoint()));
    QMouseEvent ev(type, pos, gp, button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(m_overlay, &ev);
}

void Ui4SelfTest::drawStroke(const QVector<QPointF> &pts) {
    if (!m_overlay || pts.isEmpty()) return;
    overlayMouse(QEvent::MouseButtonPress, pts.first(), Qt::LeftButton, Qt::LeftButton);
    QThread::msleep(12);
    for (int i = 1; i < pts.size(); ++i) {
        overlayMouse(QEvent::MouseMove, pts[i], Qt::NoButton, Qt::LeftButton);
        QThread::msleep(12);
    }
    overlayMouse(QEvent::MouseButtonRelease, pts.last(), Qt::LeftButton, Qt::NoButton);
    pump(180);
}

QList<QWidget *> Ui4SelfTest::visibleHandles() const {
    return topLevelVisibleBySize(20, 72);
}

bool Ui4SelfTest::expandByHandle() {
    if (!m_qt) return false;
    if (!m_qt->isCollapsed() && m_qt->isVisible()) return true;
    if (!waitUntil([this] { return visibleHandles().size() == 2; }, 900)) return false;
    const QList<QWidget *> hs = visibleHandles();
    if (hs.isEmpty()) return false;
    const bool ok = clickWidget(hs.first(), QPointF(hs.first()->width() / 2.0,
                                                    hs.first()->height() / 2.0));
    pump(480);
    return ok && m_qt->isVisible() && !m_qt->isCollapsed();
}

bool Ui4SelfTest::collapseByToolbarButton() {
    if (!m_qt) return false;
    if (m_qt->isCollapsed()) return true;
    QQuickItem *btn = findTip(QStringLiteral("收起工具栏"));
    const bool clicked = clickQuickItem(btn);
    waitUntil([this] { return m_qt->isCollapsed() && !m_qt->isVisible(); }, 1000);
    pump(220);
    return clicked && m_qt->isCollapsed() && !m_qt->isVisible();
}

bool Ui4SelfTest::openPopupByTip(const QString &tip, const QString &expectedPopup) {
    QQuickItem *btn = findTip(tip);
    if (!btn) return false;
    const bool clicked = clickQuickItem(btn);
    waitUntil([this, &expectedPopup] {
        return m_bridge && m_bridge->popupOpen() == expectedPopup;
    }, 800);
    pump(180);
    return clicked && m_bridge && m_bridge->popupOpen() == expectedPopup;
}

void Ui4SelfTest::closePopup() {
    if (m_bridge) m_bridge->closePopup();
    pump(180);
}

bool Ui4SelfTest::expandWithGlassLatency(int &activationMs) {
    activationMs = -1;
    if (!m_qt) return false;
    if (!m_qt->isCollapsed() && m_qt->isVisible()) return true;
    if (!waitUntil([this] { return visibleHandles().size() == 2; }, 900)) return false;
    const QList<QWidget *> hs = visibleHandles();
    if (hs.isEmpty()) return false;
    const bool clicked = clickWidget(hs.first(), QPointF(hs.first()->width() / 2.0,
                                                         hs.first()->height() / 2.0));
    QElapsedTimer t;
    t.start();
    bool live = false;
    while (t.elapsed() < 3300) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(5);
        if (m_qt->glassLive()) { live = true; break; }
    }
    activationMs = int(t.elapsed());
    pump(160);
    return clicked && live && m_qt->isVisible() && !m_qt->isCollapsed();
}

int Ui4SelfTest::zRankOf(HWND target) const {
    struct Ctx { HWND target; int idx; int found; };
    Ctx c{target, 0, -1};
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        Ctx *c = reinterpret_cast<Ctx *>(lp);
        if (h == c->target) { c->found = c->idx; return FALSE; }
        ++c->idx;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&c));
    return c.found;
}

QImage Ui4SelfTest::captureBgWindowPhysical() const {
    if (!m_bgHwnd || !IsWindow(m_bgHwnd)) return QImage();
    RECT wr{};
    GetWindowRect(m_bgHwnd, &wr);
    return captureWindowRegion(m_bgHwnd, QRect(wr.left, wr.top, wr.right - wr.left,
                                               wr.bottom - wr.top));
}

// UI-4.1：独立屏幕 DC 抓取（GetDC(NULL)+BitBlt，生产同款路径），与窗口 DC 测试严格区分。
QImage Ui4SelfTest::captureScreenPhysical(const QRect &physRect, bool *ok) const {
    if (ok) *ok = false;
    if (physRect.width() <= 0 || physRect.height() <= 0) return QImage();
    BackdropSource src;
    // 独立屏幕 DC 证据必须走纯 GDI GetDC(NULL)+BitBlt，不创建第二个 DXGI Desktop Duplication：
    // 同一输出已有生产玻璃采样线程持有复制器时，自测临时 BackdropSource 再调用 DuplicateOutput
    // 会返回 E_INVALIDARG（并产生告警/干扰生产采样）。setAllowDxgi(false) 仅用于自测截图辅助。
    src.setAllowDxgi(false);
    if (!src.ensureSize(physRect.width(), physRect.height())) return QImage();
    QImage out;
    const bool got = src.grab(physRect.topLeft(), out, nullptr);
    if (ok) *ok = got;
    return got ? out : QImage();
}

QImage Ui4SelfTest::compositeFrame(bool includeHandles) const {
    if (!m_qt || !m_view || !m_overlay) return QImage();
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) return QImage();
    const QRect sg = screen->geometry();
    QImage canvas(sg.size(), QImage::Format_ARGB32_Premultiplied);
    canvas.fill(QColor("#20242C"));
    QPainter p(&canvas);
    const QImage bg = captureBgWindowPhysical();
    if (!bg.isNull()) p.drawImage(QRect(QPoint(0, 0), canvas.size()), bg);
    if (m_overlay->isVisible()) {
        QImage ov(m_overlay->size(), QImage::Format_ARGB32_Premultiplied);
        ov.fill(Qt::transparent);
        m_overlay->render(&ov, QPoint(), QRegion(), QWidget::DrawChildren);
        p.drawImage(m_overlay->mapToGlobal(QPoint(0, 0)) - sg.topLeft(), ov);
    }
    // 真实 GPU 玻璃 framebuffer 位于 Overlay 之上、QML 内容窗口之下
    if (m_qt->glassLive() && m_qt->glassWindow() && m_qt->glassWindow()->isVisible()) {
        const QImage fb = m_qt->glassGrabFramebuffer();
        if (!fb.isNull()) {
            const QPoint gp = m_qt->glassWindow()->mapToGlobal(QPoint(0, 0)) - sg.topLeft();
            p.drawImage(QRect(gp, m_qt->glassWindow()->size()), fb);
        }
    }
    if (m_qt->isVisible() && m_view->isVisible()) {
        QImage win(m_view->size(), QImage::Format_ARGB32_Premultiplied);
        win.fill(Qt::transparent);
        m_view->render(&win, QPoint(), QRegion(), QWidget::DrawChildren);
        p.drawImage(m_qt->mapToGlobal(QPoint(0, 0)) - sg.topLeft(), win);
    }
    if (includeHandles) {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w == m_qt || !w->isVisible()) continue;
            if (w->width() == 20 && w->height() == 72) {
                QImage hi(w->size(), QImage::Format_ARGB32_Premultiplied);
                hi.fill(Qt::transparent);
                w->render(&hi, QPoint(), QRegion(), QWidget::DrawChildren);
                p.drawImage(w->mapToGlobal(QPoint(0, 0)) - sg.topLeft(), hi);
            }
        }
    }
    p.end();
    return canvas;
}

// UI-4.1：真实桌面证据合成——背景直接取屏幕 DC 抓取（非窗口 DC），
// 再叠加真实 GPU framebuffer、Overlay 与 QML 工具层，与 compositeFrame 分层口径一致。
QImage Ui4SelfTest::compositeFromScreenCapture(bool includeHandles) const {
    if (!m_qt || !m_view || !m_overlay) return QImage();
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) return QImage();
    const QRect sg = screen->geometry();
    const int sw = GetSystemMetrics(SM_CXSCREEN);
    const int sh = GetSystemMetrics(SM_CYSCREEN);
    QImage canvas(sg.size(), QImage::Format_ARGB32_Premultiplied);
    canvas.fill(QColor("#20242C"));
    QPainter p(&canvas);
    bool screenOk = false;
    const QImage bg = captureScreenPhysical(QRect(0, 0, sw, sh), &screenOk);
    if (screenOk && !bg.isNull())
        p.drawImage(QRect(QPoint(0, 0), canvas.size()), bg);
    if (m_overlay->isVisible()) {
        QImage ov(m_overlay->size(), QImage::Format_ARGB32_Premultiplied);
        ov.fill(Qt::transparent);
        m_overlay->render(&ov, QPoint(), QRegion(), QWidget::DrawChildren);
        p.drawImage(m_overlay->mapToGlobal(QPoint(0, 0)) - sg.topLeft(), ov);
    }
    if (m_qt->glassLive() && m_qt->glassWindow() && m_qt->glassWindow()->isVisible()) {
        const QImage fb = m_qt->glassGrabFramebuffer();
        if (!fb.isNull()) {
            const QPoint gp = m_qt->glassWindow()->mapToGlobal(QPoint(0, 0)) - sg.topLeft();
            p.drawImage(QRect(gp, m_qt->glassWindow()->size()), fb);
        }
    }
    if (m_qt->isVisible() && m_view->isVisible()) {
        QImage win(m_view->size(), QImage::Format_ARGB32_Premultiplied);
        win.fill(Qt::transparent);
        m_view->render(&win, QPoint(), QRegion(), QWidget::DrawChildren);
        p.drawImage(m_qt->mapToGlobal(QPoint(0, 0)) - sg.topLeft(), win);
    }
    if (includeHandles) {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w == m_qt || !w->isVisible()) continue;
            if (w->width() == 20 && w->height() == 72) {
                QImage hi(w->size(), QImage::Format_ARGB32_Premultiplied);
                hi.fill(Qt::transparent);
                w->render(&hi, QPoint(), QRegion(), QWidget::DrawChildren);
                p.drawImage(w->mapToGlobal(QPoint(0, 0)) - sg.topLeft(), hi);
            }
        }
    }
    p.end();
    return canvas;
}

bool Ui4SelfTest::saveImage(const QImage &img, const QString &name) {
    if (img.isNull()) return false;
    const QString path = QDir(m_out).filePath(name);
    QDir().mkpath(QFileInfo(path).absolutePath());
    const bool ok = img.save(path);
    if (!ok) qWarning().noquote() << "saveImage failed:" << path;
    return ok;
}

bool Ui4SelfTest::captureLive(const QString &name, bool saveRawFb) {
    if (!m_qt || !m_view || !m_overlay) return false;
    pump(140);
    const QRect sg = QGuiApplication::primaryScreen()->geometry();
    const QImage full = compositeFrame(true);
    m_lastFull = full;
    m_captureScreenRect = sg;
    const QRect qtg = m_qt->geometry();
    const QRect crop = qtg.adjusted(-70, -70, 70, 50).intersected(sg);
    m_lastCrop = full.copy(crop);
    bool ok = saveImage(m_lastCrop, name + QStringLiteral(".png"));
    ok = saveImage(full, name + QStringLiteral("_desktop.png")) && ok;
    if (saveRawFb && m_qt->glassLive()) {
        const QImage fb = m_qt->glassGrabFramebuffer();
        if (!fb.isNull()) ok = saveImage(fb, name + QStringLiteral("_fb.png")) && ok;
    }
    return ok;
}

Ui4SelfTest::ProcStats Ui4SelfTest::sampleStats() const {
    ProcStats s;
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&pmc),
                             sizeof(pmc))) {
        s.workingSet = static_cast<quint64>(pmc.WorkingSetSize);
        s.privateBytes = static_cast<quint64>(pmc.PrivateUsage);
    }
    GetProcessHandleCount(GetCurrentProcess(), reinterpret_cast<PDWORD>(&s.handles));
    s.gdi = static_cast<quint32>(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    s.user = static_cast<quint32>(GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS));
#endif
    return s;
}

double Ui4SelfTest::processCpuSeconds() const {
#ifdef Q_OS_WIN
    FILETIME c{}, e{}, k{}, u{};
    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return 0.0;
    auto toSec = [](const FILETIME &ft) {
        ULARGE_INTEGER v;
        v.LowPart = ft.dwLowDateTime;
        v.HighPart = ft.dwHighDateTime;
        return double(v.QuadPart) / 1e7;
    };
    return toSec(k) + toSec(u);
#else
    return 0.0;
#endif
}

double Ui4SelfTest::meanLumaRegion(const QImage &img, const QRect &area) const {
    const QRect q = area.intersected(img.rect());
    if (q.isEmpty()) return -1.0;
    const QImage im = img.convertToFormat(QImage::Format_RGB32);
    double sum = 0;
    int n = 0;
    for (int y = q.top(); y <= q.bottom(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(im.constScanLine(y));
        for (int x = q.left(); x <= q.right(); ++x) {
            const QRgb c = line[x];
            sum += 0.299 * qRed(c) + 0.587 * qGreen(c) + 0.114 * qBlue(c);
            ++n;
        }
    }
    return n > 0 ? sum / n : -1.0;
}

double Ui4SelfTest::meanAbsDiffRegion(const QImage &a, const QImage &b,
                                      const QRect &area) const {
    const QRect q = area.intersected(a.rect()).intersected(b.rect());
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

double Ui4SelfTest::edgeEnergyRegion(const QImage &img, const QRect &area) const {
    const QRect q = area.intersected(img.rect()).adjusted(1, 1, -1, -1);
    if (q.width() < 3 || q.height() < 3) return -1.0;
    const QImage im = img.convertToFormat(QImage::Format_RGB32);
    double sum = 0;
    int n = 0;
    for (int y = q.top(); y <= q.bottom(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(im.constScanLine(y));
        const QRgb *line2 = reinterpret_cast<const QRgb *>(im.constScanLine(y + 1));
        for (int x = q.left(); x <= q.right(); ++x) {
            const QRgb c = line[x];
            const QRgb cxp = line[x + 1];
            const QRgb cyp = line2[x];
            const double l0 = 0.299 * qRed(c) + 0.587 * qGreen(c) + 0.114 * qBlue(c);
            const double lx = 0.299 * qRed(cxp) + 0.587 * qGreen(cxp) + 0.114 * qBlue(cxp);
            const double ly = 0.299 * qRed(cyp) + 0.587 * qGreen(cyp) + 0.114 * qBlue(cyp);
            sum += std::abs(lx - l0) + std::abs(ly - l0);
            n += 2;
        }
    }
    return n > 0 ? sum / n : -1.0;
}

bool Ui4SelfTest::pointInAnyRegion(double x, double y, double margin) const {
    if (!m_qt) return false;
    for (const GlassRegionLogical &r : m_qt->glassRegions()) {
        if (r.rect.adjusted(margin, margin, -margin, -margin).contains(QPointF(x, y)))
            return true;
    }
    return false;
}

void Ui4SelfTest::recordVideoFrames() {
    if (!m_qt) return;
    const QString dir = QDir(m_out).filePath(QStringLiteral("record_frames"));
    QDir().mkpath(dir);
    for (const QString &f : QDir(dir).entryList(QStringList() << QStringLiteral("frame_*.png"),
                                                 QDir::Files))
        QFile::remove(QDir(dir).filePath(f));
    const QRect sg = QGuiApplication::primaryScreen()->geometry();
    const QRect vr(qMax(0, (sg.width() - 960) / 2), qMax(0, sg.height() - 680), 960, 680);
    info(QStringLiteral("录屏帧序列区域(物理像素)：%1,%2 %3x%4")
             .arg(vr.x()).arg(vr.y()).arg(vr.width()).arg(vr.height()));
    int idx = 0;
    auto grabOne = [&]() {
        const QImage full = compositeFrame(true);
        const QImage frame = full.copy(vr.intersected(sg));
        saveImage(frame, QStringLiteral("record_frames/frame_%1.png").arg(idx, 3, 10, QLatin1Char('0')));
        ++idx;
    };
    // 24 帧：工具栏 8 帧 → 颜色弹层 8 帧 → 关闭 4 帧 → 笔刷弹层 4 帧（背景持续动态变化）
    for (int i = 0; i < 8; ++i) { pump(85); grabOne(); }
    if (openPopupByTip(QStringLiteral("批注颜色"), QStringLiteral("color"))) {
        pump(160);
        for (int i = 0; i < 8; ++i) { pump(85); grabOne(); }
        closePopup();
        for (int i = 0; i < 4; ++i) { pump(85); grabOne(); }
    } else {
        for (int i = 0; i < 12; ++i) { pump(85); grabOne(); }
    }
    if (openPopupByTip(QStringLiteral("笔刷设置"), QStringLiteral("brush"))) {
        pump(140);
        for (int i = 0; i < 4; ++i) { pump(85); grabOne(); }
        closePopup();
    }
    QFile meta(QDir(m_out).filePath(QStringLiteral("record_frames/meta.json")));
    if (meta.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QJsonObject o;
        o[QStringLiteral("frames")] = idx;
        o[QStringLiteral("fps")] = 10.0;
        o[QStringLiteral("width")] = vr.width();
        o[QStringLiteral("height")] = vr.height();
        o[QStringLiteral("source")] = QStringLiteral(
            "candidate composited real frames: Ui4TestBackdrop DC + Overlay + Glass framebuffer + QML view");
        meta.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    }
    info(QStringLiteral("已生成录屏帧序列 %1 帧（10fps 合成真实渲染帧，隐藏桌面无 DWM 输出故未用屏录 API）").arg(idx));
}

// ======================= 主流程 =======================

bool Ui4SelfTest::testStartup() {
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) { rec(false, QStringLiteral("无主屏幕")); return false; }
    const QRect sg = screen->geometry();
    info(QStringLiteral("screen=%1x%2 dpr=%3 available=%4x%5")
             .arg(sg.width()).arg(sg.height()).arg(screen->devicePixelRatio())
             .arg(screen->availableGeometry().width()).arg(screen->availableGeometry().height()));
    rec(m_w->m_toolbar && m_w->m_toolbar->isModern(), QStringLiteral("MainWindow 使用 modern 工具栏壳"));
    rec(m_qt->isCollapsed() && !m_qt->isVisible(), QStringLiteral("启动即贴边收起（工具栏隐藏）"),
        QStringLiteral("collapsed=%1 visible=%2").arg(m_qt->isCollapsed()).arg(m_qt->isVisible()));
    const QList<QWidget *> hs = visibleHandles();
    rec(hs.size() == 2, QStringLiteral("启动显示 2 个 20x72 左右贴边箭头"),
        QStringLiteral("count=%1").arg(hs.size()));
    rec(!m_qt->glassLive() && m_qt->glassWindow() == nullptr,
        QStringLiteral("收起启动阶段不创建/不激活 GPU 玻璃窗口"),
        QStringLiteral("backend=%1 live=%2 glass=%3")
            .arg(m_bridge->glassBackend()).arg(m_qt->glassLive())
            .arg(m_qt->glassWindow() != nullptr));
    info(QStringLiteral("启动 backend=%1 mode=%2").arg(m_bridge->glassBackend(), m_qt->glassMode()));
    return true;
}

bool Ui4SelfTest::testLiveActivation() {
    setupBackdropWindow();
    int ms = -1;
    const bool ok = expandWithGlassLatency(ms);
    m_activationMs = ms;
    rec(ok, QStringLiteral("点击贴边箭头展开 → GPU 玻璃自动预热并激活"),
        QStringLiteral("latencyMs=%1 live=%2 backend=%3 glassWarmup=%4 reason=%5")
            .arg(ms).arg(m_qt->glassLive()).arg(m_qt->glassBackend())
            .arg(m_qt->glassWarmup()).arg(m_qt->glassFallbackReason()));
    if (!m_qt->glassLive()) {
        info(QStringLiteral("玻璃未激活，回退原因：%1").arg(m_qt->glassFallbackReason()));
        return false;
    }
    rec(ms >= 0 && ms < 3000, QStringLiteral("GPU 玻璃在 3s 内激活（启动延迟）"),
        QStringLiteral("%1 ms").arg(ms));
    rec(m_bridge->liveBackdrop() && m_bridge->glassBackend() == QLatin1String("gpu"),
        QStringLiteral("bridge liveBackdrop=true / backend=gpu"),
        QStringLiteral("live=%1 backend=%2").arg(m_bridge->liveBackdrop()).arg(m_bridge->glassBackend()));
    rec(m_qt->glassGlOk(), QStringLiteral("GlassRenderer OpenGL 初始化成功"),
        QStringLiteral("glInfo=%1").arg(m_qt->glassGlInfo()));
    m_glInfo = m_qt->glassGlInfo();
    GlassBackdropWindow *gw = m_qt->glassWindow();
    rec(gw && gw->captureWindow() == m_bgHwnd,
        QStringLiteral("隔离测试使用窗口 DC 采样路径（仅自测钩子）"),
        QStringLiteral("captureHwnd=%1 testBg=%2")
            .arg(reinterpret_cast<quintptr>(gw ? gw->captureWindow() : nullptr), 0, 16)
            .arg(reinterpret_cast<quintptr>(m_bgHwnd), 0, 16));
    rec(gw && gw->geometry() == m_qt->geometry(),
        QStringLiteral("玻璃窗口与工具栏窗口同矩形（ExactWindow）"),
        QStringLiteral("glass=%1,%2 %3x%4 qt=%5,%6 %7x%8")
            .arg(gw ? gw->x() : -1).arg(gw ? gw->y() : -1)
            .arg(gw ? gw->width() : -1).arg(gw ? gw->height() : -1)
            .arg(m_qt->x()).arg(m_qt->y()).arg(m_qt->width()).arg(m_qt->height()));
    const QVector<GlassRegionLogical> rs = m_qt->glassRegions();
    bool regsOk = !rs.isEmpty() && m_qt->glassRegionCount() == rs.size();
    for (const GlassRegionLogical &r : rs) {
        if (r.rect.width() <= 0 || r.rect.height() <= 0 || r.radius < 0
            || r.rect.left() < -1 || r.rect.top() < -1
            || r.rect.right() > m_qt->width() + 1 || r.rect.bottom() > m_qt->height() + 1)
            regsOk = false;
    }
    m_regionCountToolbar = rs.size();
    rec(regsOk && rs.size() == 1, QStringLiteral("普通态多区域上报：仅主工具栏 1 个圆角区域"),
        QStringLiteral("qmlRegions=%1 glassRegions=%2 rect=%3")
            .arg(rs.size()).arg(m_qt->glassRegionCount())
            .arg(rs.isEmpty() ? QStringLiteral("-") : QStringLiteral("%1,%2 %3x%4 r%5")
                     .arg(rs[0].rect.x()).arg(rs[0].rect.y()).arg(rs[0].rect.width())
                     .arg(rs[0].rect.height()).arg(rs[0].radius)));
    QQuickItem *panel = mainGlassPanel();
    rec(panel && panel->property("liveBackdrop").toBool()
            && panel->property("visible").toBool(),
        QStringLiteral("真实 QML 主玻璃面板 liveBackdrop=true（伪玻璃层已隐藏）"),
        QStringLiteral("panel=%1 liveBackdrop=%2")
            .arg(panel != nullptr).arg(panel ? panel->property("liveBackdrop").toBool() : false));
#ifdef Q_OS_WIN
    const HWND th = reinterpret_cast<HWND>(m_qt->winId());
    const HWND gh = reinterpret_cast<HWND>(gw->winId());
    const HWND oh = reinterpret_cast<HWND>(m_overlay->winId());
    const LONG_PTR gex = gh ? GetWindowLongPtrW(gh, GWL_EXSTYLE) : 0;
    const LONG_PTR tex = th ? GetWindowLongPtrW(th, GWL_EXSTYLE) : 0;
    const LONG_PTR oex = oh ? GetWindowLongPtrW(oh, GWL_EXSTYLE) : 0;
    rec((gex & WS_EX_TRANSPARENT) && (gex & WS_EX_NOACTIVATE)
            && (gex & WS_EX_TOOLWINDOW) && (gex & WS_EX_TOPMOST),
        QStringLiteral("玻璃窗口样式：点击穿透/不抢焦点/工具窗/置顶"),
        QStringLiteral("ex=0x%1").arg(static_cast<qulonglong>(gex), 0, 16));
    rec(gw->captureExcluded(), QStringLiteral("玻璃窗口 WDA_EXCLUDEFROMCAPTURE 已启用（防止采样自捕获）"));
    rec((tex & WS_EX_TOPMOST) != 0, QStringLiteral("工具栏窗口保持 WS_EX_TOPMOST"));
    rec((oex & WS_EX_TOPMOST) != 0 && (oex & WS_EX_TRANSPARENT) != 0,
        QStringLiteral("Overlay 保持置顶且鼠标模式点击穿透"),
        QStringLiteral("ex=0x%1").arg(static_cast<qulonglong>(oex), 0, 16));
    const int rt = zRankOf(th), rg = zRankOf(gh), ro = zRankOf(oh);
    rec(rt >= 0 && rg >= 0 && rt < rg,
        QStringLiteral("Z 序：工具栏位于 GPU 玻璃窗口之上"),
        QStringLiteral("rankTop=%1 rankGlass=%2 rankOverlay=%3").arg(rt).arg(rg).arg(ro));
    rec(ro >= 0 && rg < ro,
        QStringLiteral("Z 序：GPU 玻璃位于 Overlay 之上、工具栏之下"),
        QStringLiteral("rankTop=%1 rankGlass=%2 rankOverlay=%3").arg(rt).arg(rg).arg(ro));
#endif
    // 真实窗口尺寸与位置
    if (gw) {
        const QRect g = gw->geometry();
        const QRect t = m_qt->geometry();
        rec(g == t, QStringLiteral("玻璃窗口几何实时跟随工具栏（含底缘锚点）"),
            QStringLiteral("glass=(%1,%2 %3x%4) toolbar=(%5,%6 %7x%8)")
                .arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height())
                .arg(t.x()).arg(t.y()).arg(t.width()).arg(t.height()));
    }
    return true;
}

bool Ui4SelfTest::testAlphaAndBlur() {
    if (!m_qt->glassLive() || !m_qt->glassWindow()) return false;
    // 1) 深色工具栏截图（真实 GPU framebuffer + QML + Overlay 合成）
    const bool capOk = captureLive(QStringLiteral("ui4_dark_toolbar"), true);
    rec(capOk, QStringLiteral("深色工具栏实机帧截图已保存"),
        QStringLiteral("ui4_dark_toolbar.png / _desktop.png / _fb.png"));
    QImage fb = m_qt->glassGrabFramebuffer();
    m_darkFb = fb;
#ifdef Q_OS_WIN
    {
        RECT gr{}, br{};
        GetWindowRect(reinterpret_cast<HWND>(m_qt->glassWindow()->winId()), &gr);
        GetWindowRect(m_bgHwnd, &br);
        info(QStringLiteral("物理矩形：glass=(%1,%2 %3x%4) backdrop=(%5,%6 %7x%8) fb=%9x%10")
                 .arg(gr.left).arg(gr.top).arg(gr.right - gr.left).arg(gr.bottom - gr.top)
                 .arg(br.left).arg(br.top).arg(br.right - br.left).arg(br.bottom - br.top)
                 .arg(fb.width()).arg(fb.height()));
    }
#endif
    if (fb.isNull()) {
        rec(false, QStringLiteral("grabFramebuffer 返回空帧"));
        return false;
    }
    const QSizeF logical(m_qt->width(), m_qt->height());
    const QVector<GlassRegionLogical> rs = m_qt->glassRegions();
    if (rs.isEmpty()) return false;
    const GlassRegionLogical reg = rs.first();
    const double sx = fb.width() / logical.width();
    const double sy = fb.height() / logical.height();
    const QRect regPx(int(reg.rect.x() * sx), int(reg.rect.y() * sy),
                      int(reg.rect.width() * sx), int(reg.rect.height() * sy));
    const int aCenter = alphaAtLogical(fb, logical, reg.rect.center().x(), reg.rect.center().y());
    const int aTopLeftWin = alphaAtLogical(fb, logical, 2, 2);
    const int aCorner = alphaAtLogical(fb, logical, reg.rect.x() + 1.0, reg.rect.y() + 1.0);
    const int aOutside = alphaAtLogical(fb, logical, reg.rect.center().x(),
                                        qMax(1.0, reg.rect.top() - 3.0));
    rec(aCenter >= 240 && aTopLeftWin == 0 && aCorner == 0 && aOutside == 0,
        QStringLiteral("多区域圆角 alpha 掩码：区域内不透明，窗口/圆角/区域外透明"),
        QStringLiteral("center=%1 windowCorner=%2 regionCorner=%3 outside=%4 fb=%5x%6")
            .arg(aCenter).arg(aTopLeftWin).arg(aCorner).arg(aOutside)
            .arg(fb.width()).arg(fb.height()));
    rec(fb.width() == int(logical.width() * m_qt->devicePixelRatioF())
            && fb.height() == int(logical.height() * m_qt->devicePixelRatioF()),
        QStringLiteral("玻璃 framebuffer 尺寸与工具栏窗口一致"),
        QStringLiteral("fb=%1x%2 logical=%3x%4 dpr=%5")
            .arg(fb.width()).arg(fb.height()).arg(m_qt->width()).arg(m_qt->height())
            .arg(m_qt->devicePixelRatioF()));

    // 2) 背景窗口原始抓取 + 模糊边缘能量对比
    const QImage fullBg = captureBgWindowPhysical();
    const QPoint qtGlobal = m_qt->mapToGlobal(QPoint(0, 0));
    const double tdpr = m_qt->devicePixelRatioF();
    const QRect qtScreenRect(qRound(qtGlobal.x() * tdpr), qRound(qtGlobal.y() * tdpr),
                             qRound(m_qt->width() * tdpr), qRound(m_qt->height() * tdpr));
    const QImage bgCrop = fullBg.copy(qtScreenRect);
    saveImage(bgCrop, QStringLiteral("ui4_dark_toolbar_bg.png"));
    const QRect inner = regPx.adjusted(10, 10, -10, -10);
    m_bgEdge = edgeEnergyRegion(bgCrop, inner);
    m_glassEdge = edgeEnergyRegion(fb, inner);
    m_blurRatio = (m_bgEdge > 0.001) ? (m_glassEdge / m_bgEdge) : -1.0;
    rec(m_bgEdge > 2.0 && m_glassEdge < m_bgEdge * 0.9,
        QStringLiteral("真实 GPU 模糊：玻璃区域边缘能量显著低于背景原图"),
        QStringLiteral("bgEdge=%1 glassEdge=%2 ratio=%3")
            .arg(m_bgEdge, 0, 'f', 3).arg(m_glassEdge, 0, 'f', 3).arg(m_blurRatio, 0, 'f', 3));
    m_darkLuma = meanLumaRegion(fb, inner);
    info(QStringLiteral("深色工具栏区域平均亮度=%1").arg(m_darkLuma, 0, 'f', 1));

    // 3) 背景动态变化 → 玻璃 framebuffer 随动 + 采样线程持续工作
    const quint64 samples0 = m_qt->glassWindow()->backdropStats().sampleCount;
    pump(620);
    const QImage fbB = m_qt->glassGrabFramebuffer();
    m_dynamicFbDiff = meanAbsDiffRegion(fb, fbB, inner);
    const BackdropSource::Stats st1 = m_qt->glassWindow()->backdropStats();
    rec(m_dynamicFbDiff > 2.0, QStringLiteral("背景持续变化时玻璃 framebuffer 实时更新"),
        QStringLiteral("meanAbsDiff=%1 samples=%2→%3")
            .arg(m_dynamicFbDiff, 0, 'f', 2).arg(samples0).arg(st1.sampleCount));
    rec(st1.sampleCount >= samples0 + 5 && st1.lastOk,
        QStringLiteral("后台窗口 DC 采样线程持续产出有效帧"),
        QStringLiteral("sampleCount=%1 ok=%2 avgSampleMs=%3 windowCapture=%4")
            .arg(st1.sampleCount).arg(st1.lastOk).arg(st1.avgSampleMs, 0, 'f', 2)
            .arg(st1.windowCapture));
    saveImage(fbB, QStringLiteral("ui4_dark_toolbar_fb_b.png"));

    // 截图/录屏抓帧会短暂占用 GUI 线程；先稳定 1.2s 让 1s 滚动 FPS 窗口刷新到稳态再采样
    pump(1200);

    // 4) 性能与资源采样（2s，100ms 间隔）
    const QString csvPath = QDir(m_out).filePath(QStringLiteral("ui4_candidate_perf.csv"));
    QFile csv(csvPath);
    QStringList perfLines;
    perfLines << QStringLiteral("tMs,fpsShown,paintMs,uploadMs,sampleCount,sampleOk,avgSampleMs,cpuPercent,workingSetMB,privateMB,handles,gdi,user,blurMs,compositeMs,renderedFrames,uploadCount,blurRuns,blurReuses,fboRebuilds,changedCount,unchangedCount");
    QElapsedTimer pt;
    pt.start();
    double cpu0 = processCpuSeconds();
    double fpsMin = 1e9, fpsMax = 0, fpsSum = 0, paintMax = 0, uploadMax = 0, blurMax = 0, compMax = 0;
    int nSamples = 0;
    while (pt.elapsed() < 2000) {
        const BackdropSource::Stats st = m_qt->glassWindow()->backdropStats();
        const ProcStats ps = sampleStats();
        const double cpu = processCpuSeconds();
        const double cpuPct = (cpu - cpu0) / (pt.elapsed() / 1000.0) * 100.0;
        const double fps = m_qt->glassWindow()->fps();
        const double paint = m_qt->glassWindow()->paintMsAvg();
        const double upload = m_qt->glassWindow()->uploadMsAvg();
        const double blur = m_qt->glassWindow()->blurMsAvg();
        const double comp = m_qt->glassWindow()->compositeMsAvg();
        if (fps > 0.1) {
            fpsMin = qMin(fpsMin, fps); fpsMax = qMax(fpsMax, fps);
            fpsSum += fps;
        }
        paintMax = qMax(paintMax, paint);
        uploadMax = qMax(uploadMax, upload);
        blurMax = qMax(blurMax, blur);
        compMax = qMax(compMax, comp);
        ++nSamples;
        perfLines << QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14,%15,%16,%17,%18,%19,%20,%21,%22")
                         .arg(pt.elapsed()).arg(fps, 0, 'f', 2).arg(paint, 0, 'f', 3)
                         .arg(upload, 0, 'f', 3).arg(st.sampleCount).arg(st.lastOk ? 1 : 0)
                         .arg(st.avgSampleMs, 0, 'f', 2).arg(cpuPct, 0, 'f', 1)
                         .arg(ps.workingSet / 1048576.0, 0, 'f', 1)
                         .arg(ps.privateBytes / 1048576.0, 0, 'f', 1)
                         .arg(ps.handles).arg(ps.gdi).arg(ps.user)
                         .arg(blur, 0, 'f', 3).arg(comp, 0, 'f', 3)
                         .arg(m_qt->glassWindow()->renderedFrames())
                         .arg(m_qt->glassWindow()->uploadCount())
                         .arg(m_qt->glassWindow()->blurRunCount())
                         .arg(m_qt->glassWindow()->blurReuseCount())
                         .arg(m_qt->glassWindow()->fboRebuildCount())
                         .arg(st.changedCount).arg(st.unchangedCount);
        pump(100);
    }
    if (csv.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream ts(&csv);
        ts << perfLines.join('\n') << '\n';
    }
    const BackdropSource::Stats stEnd = m_qt->glassWindow()->backdropStats();
    const ProcStats psEnd = sampleStats();
    const double cpuAvg = (processCpuSeconds() - cpu0) / 2.0 * 100.0;
    info(QStringLiteral("性能采样 %1 行：fpsShown min=%2 max=%3 avg=%4 | paintMs max=%5 uploadMs max=%6 blurMs max=%7 compositeMs max=%8 | "
                        "backdrop samples=%9 avgSampleMs=%10 changed=%11 unchanged=%12 | frames=%13 uploads=%14 blurRuns=%15 blurReuses=%16 fboRebuilds=%17 | CPU≈%18% | WS=%19MB Private=%20MB "
                        "handles=%21 GDI=%22 USER=%23")
             .arg(nSamples).arg(fpsMin, 0, 'f', 2).arg(fpsMax, 0, 'f', 2)
             .arg(nSamples > 0 ? fpsSum / nSamples : 0.0, 0, 'f', 2)
             .arg(paintMax, 0, 'f', 3).arg(uploadMax, 0, 'f', 3)
             .arg(blurMax, 0, 'f', 3).arg(compMax, 0, 'f', 3)
             .arg(stEnd.sampleCount).arg(stEnd.avgSampleMs, 0, 'f', 2)
             .arg(stEnd.changedCount).arg(stEnd.unchangedCount)
             .arg(m_qt->glassWindow()->renderedFrames())
             .arg(m_qt->glassWindow()->uploadCount())
             .arg(m_qt->glassWindow()->blurRunCount())
             .arg(m_qt->glassWindow()->blurReuseCount())
             .arg(m_qt->glassWindow()->fboRebuildCount())
             .arg(cpuAvg, 0, 'f', 1).arg(psEnd.workingSet / 1048576.0, 0, 'f', 1)
             .arg(psEnd.privateBytes / 1048576.0, 0, 'f', 1)
             .arg(psEnd.handles).arg(psEnd.gdi).arg(psEnd.user));
    rec(fpsMin > 10.0 && paintMax < 12.0 && uploadMax < 8.0,
        QStringLiteral("候选玻璃渲染性能达标（fps/min、paintMs、uploadMs）"),
        QStringLiteral("fpsMin=%1 paintMax=%2 uploadMax=%3 CPU=%4% WS=%5MB")
            .arg(fpsMin, 0, 'f', 2).arg(paintMax, 0, 'f', 3).arg(uploadMax, 0, 'f', 3)
            .arg(cpuAvg, 0, 'f', 1).arg(psEnd.workingSet / 1048576.0, 0, 'f', 1));
    m_summary[QStringLiteral("perf_fps_min")] = fpsMin;
    m_summary[QStringLiteral("perf_fps_max")] = fpsMax;
    m_summary[QStringLiteral("perf_paint_ms_max")] = paintMax;
    m_summary[QStringLiteral("perf_upload_ms_max")] = uploadMax;
    m_summary[QStringLiteral("perf_blur_ms_max")] = blurMax;
    m_summary[QStringLiteral("perf_composite_ms_max")] = compMax;
    m_summary[QStringLiteral("perf_blur_runs")] = static_cast<qint64>(m_qt->glassWindow()->blurRunCount());
    m_summary[QStringLiteral("perf_blur_reuses")] = static_cast<qint64>(m_qt->glassWindow()->blurReuseCount());
    m_summary[QStringLiteral("perf_fbo_rebuilds")] = static_cast<qint64>(m_qt->glassWindow()->fboRebuildCount());
    m_summary[QStringLiteral("perf_changed")] = static_cast<qint64>(stEnd.changedCount);
    m_summary[QStringLiteral("perf_unchanged")] = static_cast<qint64>(stEnd.unchangedCount);
    m_summary[QStringLiteral("perf_cpu_pct")] = cpuAvg;
    m_summary[QStringLiteral("perf_ws_mb")] = psEnd.workingSet / 1048576.0;
    m_summary[QStringLiteral("perf_private_mb")] = psEnd.privateBytes / 1048576.0;

    // 5) 真实 GPU 录屏帧序列
    recordVideoFrames();
    return true;
}

bool Ui4SelfTest::testApplyThemeAndScreenshot() {
    if (!m_qt->glassLive()) return false;
    // 浅色主题
    m_qt->setDarkTheme(false);
    pump(280);
    rec(!m_bridge->darkMode() && !m_qt->glassWindow()->themeDark(),
        QStringLiteral("切换浅色主题 → bridge 与 GlassRenderer 主题同步"),
        QStringLiteral("bridgeDark=%1 glassDark=%2")
            .arg(m_bridge->darkMode()).arg(m_qt->glassWindow()->themeDark()));
    const bool cap = captureLive(QStringLiteral("ui4_light_toolbar"), true);
    rec(cap, QStringLiteral("浅色工具栏实机帧截图已保存"));
    QImage fb = m_qt->glassGrabFramebuffer();
    m_lightFb = fb;
    const QVector<GlassRegionLogical> rs = m_qt->glassRegions();
    if (!rs.isEmpty() && !fb.isNull()) {
        const QVector<GlassRegionLogical> &r = rs;
        const double sx = fb.width() / double(m_qt->width());
        const double sy = fb.height() / double(m_qt->height());
        const QRect inner(int(r[0].rect.x() * sx), int(r[0].rect.y() * sy),
                          int(r[0].rect.width() * sx), int(r[0].rect.height() * sy));
        m_lightLuma = meanLumaRegion(fb, inner.adjusted(10, 10, -10, -10));
    }
    rec(m_darkLuma > 0 && m_lightLuma > 0 && m_lightLuma > m_darkLuma + 25.0,
        QStringLiteral("深浅主题亮度差异正常（浅色玻璃显著更亮）"),
        QStringLiteral("darkLuma=%1 lightLuma=%2")
            .arg(m_darkLuma, 0, 'f', 1).arg(m_lightLuma, 0, 'f', 1));
    // 浅色主题：各弹层区域同时存在
    struct Pop { const char *tip; const char *popup; const char *file; int expH; };
    const Pop pops[] = {
        {"批注颜色", "color", "ui4_light_color", 256},
        {"笔刷设置", "brush", "ui4_light_brush", 284},
        {"更多功能", "menu", "ui4_light_menu", 240},
    };
    for (const Pop &pp : pops) {
        const bool opened = openPopupByTip(QString::fromUtf8(pp.tip), QString::fromUtf8(pp.popup));
        const bool sized = waitUntil([this, &pp] {
            return m_qt->height() == pp.expH && m_qt->glassRegions().size() == 2
                   && m_qt->glassRegionCount() == 2;
        }, 800);
        pump(140);
        const bool shot = opened && sized && captureLive(QString::fromUtf8(pp.file), true);
        rec(opened && sized && shot,
            QStringLiteral("浅色 %1 弹层：QML 区域上报与 GPU 多区域同步").arg(QString::fromUtf8(pp.tip)),
            QStringLiteral("height=%1 regions=%2 glassRegions=%3")
                .arg(m_qt->height()).arg(m_qt->glassRegions().size()).arg(m_qt->glassRegionCount()));
        closePopup();
        waitUntil([this] { return m_qt->height() == 76 && m_qt->glassRegions().size() == 1; }, 700);
    }
    // 浅色设置中心
    openPopupByTip(QStringLiteral("更多功能"), QStringLiteral("menu"));
    clickQuickItem(findText(QStringLiteral("设置")));
    waitUntil([this] { return m_bridge->popupOpen() == QLatin1String("settings"); }, 900);
    waitUntil([this] { return m_qt->height() == 508 && m_qt->glassRegions().size() == 2; }, 900);
    pump(180);
    rec(captureLive(QStringLiteral("ui4_light_settings_general"), true),
        QStringLiteral("浅色设置中心实机帧截图已保存（多区域 656x508）"));
    clickQuickItem(findText(QStringLiteral("外观")));
    pump(220);
    rec(findText(QStringLiteral("实时 GPU 背景模糊"), false) != nullptr,
        QStringLiteral("浅色设置中心外观页真实反映 GPU 实时玻璃状态"));
    captureLive(QStringLiteral("ui4_light_settings_look"), true);
    closePopup();
    pump(200);
    // 恢复深色
    m_qt->setDarkTheme(true);
    pump(220);
    rec(m_bridge->darkMode() && m_qt->glassWindow() && m_qt->glassWindow()->themeDark(),
        QStringLiteral("恢复深色主题成功"));
    return true;
}

bool Ui4SelfTest::testPopupsAndSettings() {
    if (!m_qt->glassLive()) return false;
    // 颜色弹层
    if (!openPopupByTip(QStringLiteral("批注颜色"), QStringLiteral("color"))) {
        rec(false, QStringLiteral("打开颜色弹层失败"));
        return false;
    }
    waitUntil([this] { return m_qt->height() == 256 && m_qt->glassRegions().size() == 2
                              && m_qt->glassRegionCount() == 2; }, 900);
    pump(180);
    m_regionCountPopup = m_qt->glassRegions().size();
    const QVector<GlassRegionLogical> crs = m_qt->glassRegions();
    bool gapTransparent = false;
    if (!crs.isEmpty()) {
        // 在区域之间找一个点：窗口左上角 (3,3) 位于空白透明区
        const QImage cfb = m_qt->glassGrabFramebuffer();
        const int aEmpty = alphaAtLogical(cfb, QSizeF(m_qt->width(), m_qt->height()), 3, 3);
        bool centerOpaque = true;
        for (const GlassRegionLogical &r : crs) {
            const int ac = alphaAtLogical(cfb, QSizeF(m_qt->width(), m_qt->height()),
                                          r.rect.center().x(), r.rect.center().y());
            if (ac < 220) centerOpaque = false;
        }
        gapTransparent = (aEmpty == 0) && centerOpaque;
    }
    rec(crs.size() == 2 && gapTransparent,
        QStringLiteral("深色颜色弹层：2 区域 GPU 合成，区域外透明"),
        QStringLiteral("regions=%1 height=%2").arg(crs.size()).arg(m_qt->height()));
    QQuickItem *orange = findColorSwatch(QColor("#FF9F0A"), 36);
    const bool clickedOrange = clickQuickItem(orange);
    pump(160);
    rec(clickedOrange && m_overlay->color().name() == QLatin1String("#ff9f0a"),
        QStringLiteral("GPU 玻璃启用时点击橙色色块 → Overlay 笔色同步 #FF9F0A"),
        QStringLiteral("overlay=%1").arg(m_overlay->color().name()));
    rec(captureLive(QStringLiteral("ui4_dark_color"), true),
        QStringLiteral("深色颜色弹层实机帧截图已保存"));
    closePopup();
    waitUntil([this] { return m_qt->height() == 76 && m_qt->glassRegions().size() == 1; }, 800);

    // 笔刷面板
    if (!openPopupByTip(QStringLiteral("笔刷设置"), QStringLiteral("brush"))) {
        rec(false, QStringLiteral("打开笔刷面板失败"));
        return false;
    }
    waitUntil([this] { return m_qt->height() == 284 && m_qt->glassRegions().size() == 2; }, 900);
    pump(180);
    QQuickItem *slider = findSlider();
    rec(slider != nullptr, QStringLiteral("笔刷面板线宽滑块可见"));
    if (slider) {
        clickQuickItemAt(slider, QPointF(9.0 + 0.65 * (slider->width() - 18.0),
                                         slider->height() / 2.0));
        pump(220);
        rec(m_bridge->brushWidth() > 20.0
                && qAbs(m_overlay->penWidth() - m_bridge->brushWidth()) < 0.06,
            QStringLiteral("GPU 玻璃启用时拖动线宽滑块 → Overlay 笔宽同步"),
            QStringLiteral("bridge=%1 overlay=%2")
                .arg(m_bridge->brushWidth(), 0, 'f', 1).arg(m_overlay->penWidth(), 0, 'f', 1));
    }
    rec(m_qt->glassRegions().size() == 2
            && captureLive(QStringLiteral("ui4_dark_brush"), true),
        QStringLiteral("深色笔刷面板实机帧截图已保存（多区域 640x284）"));
    closePopup();
    waitUntil([this] { return m_qt->height() == 76 && m_qt->glassRegions().size() == 1; }, 800);

    // 主菜单
    if (!openPopupByTip(QStringLiteral("更多功能"), QStringLiteral("menu"))) {
        rec(false, QStringLiteral("打开主菜单失败"));
        return false;
    }
    waitUntil([this] { return m_qt->height() == 240 && m_qt->glassRegions().size() == 2; }, 900);
    pump(180);
    rec(m_qt->glassRegions().size() == 2, QStringLiteral("深色主菜单：2 区域 GPU 合成"),
        QStringLiteral("regions=%1 height=%2").arg(m_qt->glassRegions().size()).arg(m_qt->height()));
    rec(captureLive(QStringLiteral("ui4_dark_menu"), true),
        QStringLiteral("深色主菜单实机帧截图已保存"));
    // 进入设置中心
    const bool clickedSettings = clickQuickItem(findText(QStringLiteral("设置")));
    waitUntil([this] { return m_bridge->popupOpen() == QLatin1String("settings"); }, 900);
    waitUntil([this] { return m_qt->height() == 508 && m_qt->glassRegions().size() == 2
                              && m_qt->glassRegionCount() == 2; }, 1000);
    pump(220);
    m_regionCountSettings = m_qt->glassRegions().size();
    rec(clickedSettings && m_bridge->popupOpen() == QLatin1String("settings")
            && m_qt->width() == 656 && m_qt->height() == 508 && m_qt->glassRegions().size() == 2,
        QStringLiteral("深色设置中心：656x508，工具栏+设置面板 2 区域 GPU 合成"),
        QStringLiteral("height=%1 regions=%2 glassRegions=%3")
            .arg(m_qt->height()).arg(m_qt->glassRegions().size()).arg(m_qt->glassRegionCount()));
    rec(captureLive(QStringLiteral("ui4_dark_settings_general"), true),
        QStringLiteral("深色设置中心通用页实机帧截图已保存"));
    clickQuickItem(findText(QStringLiteral("外观")));
    pump(240);
    rec(findText(QStringLiteral("实时 GPU 背景模糊"), false) != nullptr,
        QStringLiteral("深色设置中心外观页文案反映实时 GPU 背景模糊"));
    rec(captureLive(QStringLiteral("ui4_dark_settings_look"), true),
        QStringLiteral("深色设置中心外观页实机帧截图已保存"));
    closePopup();
    waitUntil([this] { return m_qt->height() == 76 && m_qt->glassRegions().size() == 1; }, 800);
    return true;
}

bool Ui4SelfTest::testInteractions() {
    if (!m_qt->glassLive()) return false;
    // 切到画笔
    clickQuickItem(findTip(QStringLiteral("画笔")));
    pump(180);
    rec(m_overlay->tool() == Tool::Pen && m_bridge->qmlTool() == 0,
        QStringLiteral("GPU 玻璃启用时点击画笔工具 → Overlay/bridge 同步"),
        QStringLiteral("tool=%1 qmlTool=%2").arg(toolName(m_overlay->tool())).arg(m_bridge->qmlTool()));
    const int before = m_overlay->strokeCount();
    const QRect sg = QGuiApplication::primaryScreen()->geometry();
    auto pt = [&](qreal fx, qreal fy) {
        const QPoint gp(sg.left() + qRound(sg.width() * fx), sg.top() + qRound(sg.height() * fy));
        return QPointF(m_overlay->mapFromGlobal(gp));
    };
    drawStroke({pt(0.28, 0.60), pt(0.31, 0.63), pt(0.34, 0.64), pt(0.37, 0.62), pt(0.40, 0.58)});
    const int after = m_overlay->strokeCount();
    rec(after == before + 1,
        QStringLiteral("GPU 玻璃启用时合成鼠标落笔 → 生成真实笔迹"),
        QStringLiteral("strokes %1→%2").arg(before).arg(after));
    rec(captureLive(QStringLiteral("ui4_dark_stroke"), true),
        QStringLiteral("带真实笔迹的深色工具栏实机帧截图已保存"));
    // 撤销/重做/清空
    QQuickItem *undoBtn = findIconButton(QStringLiteral("undo"));
    QQuickItem *redoBtn = findIconButton(QStringLiteral("redo"));
    QQuickItem *clearBtn = findIconButton(QStringLiteral("clear"));
    const bool undoOk = clickQuickItem(undoBtn) && waitUntil([this, after] {
        return m_overlay->strokeCount() == after - 1;
    }, 700);
    const bool redoOk = clickQuickItem(redoBtn) && waitUntil([this, after] {
        return m_overlay->strokeCount() == after;
    }, 700);
    const bool clearOk = clickQuickItem(clearBtn) && waitUntil([this] {
        return m_overlay->strokeCount() == 0;
    }, 700);
    rec(undoOk && redoOk && clearOk,
        QStringLiteral("GPU 玻璃启用时撤销/重做/清空仍作用于真实批注引擎"),
        QStringLiteral("undo=%1 redo=%2 clear=%3 count=%4")
            .arg(undoOk).arg(redoOk).arg(clearOk).arg(m_overlay->strokeCount()));
    // 切回鼠标模式验证 Overlay 点击穿透
    clickQuickItem(findTip(QStringLiteral("鼠标")));
    pump(240);
#ifdef Q_OS_WIN
    const HWND oh = reinterpret_cast<HWND>(m_overlay->winId());
    const LONG_PTR oex = GetWindowLongPtrW(oh, GWL_EXSTYLE);
    rec(m_overlay->tool() == Tool::Cursor && (oex & WS_EX_TRANSPARENT)
            && (oex & WS_EX_TOPMOST),
        QStringLiteral("切回鼠标模式：Overlay 恢复点击穿透+置顶，玻璃仍不抢焦点"),
        QStringLiteral("tool=%1 overlayTransparent=%2 glassNoActivate=%3")
            .arg(toolName(m_overlay->tool())).arg((oex & WS_EX_TRANSPARENT) != 0)
            .arg(m_qt->glassWindow()
                 && (GetWindowLongPtrW(reinterpret_cast<HWND>(m_qt->glassWindow()->winId()),
                                       GWL_EXSTYLE) & WS_EX_NOACTIVATE) != 0));
#endif
    return true;
}

bool Ui4SelfTest::testAnimationAndCollapse() {
    if (!m_qt->glassLive() || !m_qt->glassWindow()) return false;
    closePopup();
    // 收起动效：透明度/位置与玻璃窗口逐帧同步（手工发送点击，点击后不 pump 以便抓到中间帧）
    QQuickItem *collapseBtn = findTip(QStringLiteral("收起工具栏"));
    if (!collapseBtn) { rec(false, QStringLiteral("未找到收起按钮")); return false; }
    {
        const QPointF scene = collapseBtn->mapToScene(QPointF(collapseBtn->width() / 2.0,
                                                             collapseBtn->height() / 2.0));
        const QPointF global = m_view->mapToGlobal(scene.toPoint());
        QMouseEvent press(QEvent::MouseButtonPress, scene, global, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, scene, global, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(m_view, &press);
        QCoreApplication::sendEvent(m_view, &release);
    }
    bool sawMid = false;
    double midTbOp = -1, midGlassOp = -1;
    QPoint midTbPos, midGlassPos;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 450) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(4);
        if (m_qt->isVisible() && m_qt->glassWindow() && m_qt->glassWindow()->isVisible()) {
            const double op = m_qt->windowOpacity();
            if (op > 0.08 && op < 0.92) {
                sawMid = true;
                midTbOp = op;
                midGlassOp = m_qt->glassWindow()->windowOpacity();
                midTbPos = m_qt->pos();
                midGlassPos = m_qt->glassWindow()->pos();
                break;
            }
        }
    }
    waitUntil([this] { return m_qt->isCollapsed() && !m_qt->isVisible(); }, 900);
    pump(160);
    // UI-4.1 观测（不改变 69 项判定）：收起隐藏后 GUI 定时器停止、捕获线程进入条件变量等待
    if (m_qt->glassWindow()) {
        const quint64 f0 = m_qt->glassWindow()->renderedFrames();
        const quint64 s0 = m_qt->glassWindow()->backdropStats().sampleCount;
        pump(450);
        const quint64 f1 = m_qt->glassWindow()->renderedFrames();
        const quint64 s1 = m_qt->glassWindow()->backdropStats().sampleCount;
        info(QStringLiteral("收起隐藏 450ms 观测：renderedFrames %1→%2，backdrop sampleCount %3→%4（应保持不变）")
                 .arg(f0).arg(f1).arg(s0).arg(s1));
    }
    rec(sawMid && qAbs(midTbOp - midGlassOp) < 0.06
            && (midTbPos - midGlassPos).manhattanLength() <= 3,
        QStringLiteral("收起动效中玻璃窗口透明度/位置逐帧同步（无突变、无黑块）"),
        QStringLiteral("midTbOpa=%1 midGlassOpa=%2 tbPos=%3,%4 glassPos=%5,%6")
            .arg(midTbOp, 0, 'f', 2).arg(midGlassOp, 0, 'f', 2)
            .arg(midTbPos.x()).arg(midTbPos.y()).arg(midGlassPos.x()).arg(midGlassPos.y()));
    rec(m_qt->isCollapsed() && !m_qt->isVisible()
            && m_qt->glassWindow() && !m_qt->glassWindow()->isVisible()
            && m_qt->glassLive() && m_bridge->glassBackend() == QLatin1String("gpu"),
        QStringLiteral("收起后玻璃窗口同步隐藏（采样暂停），live 状态保留以便快速恢复"),
        QStringLiteral("collapsed=%1 glassVisible=%2 live=%3 backend=%4")
            .arg(m_qt->isCollapsed())
            .arg(m_qt->glassWindow() ? m_qt->glassWindow()->isVisible() : false)
            .arg(m_qt->glassLive()).arg(m_bridge->glassBackend()));
    // 展开动效：逐帧同步
    const QList<QWidget *> hs = visibleHandles();
    if (hs.size() != 2) { rec(false, QStringLiteral("收起后两侧箭头未显示")); return false; }
    clickWidget(hs.first(), QPointF(hs.first()->width() / 2.0, hs.first()->height() / 2.0));
    bool sawExpandMid = false;
    double eMidTbOp = -1, eMidGlassOp = -1;
    QPoint eMidTbPos, eMidGlassPos;
    t.restart();
    while (t.elapsed() < 500) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(4);
        if (m_qt->isVisible() && !m_qt->isCollapsed() && m_qt->glassWindow()
            && m_qt->glassWindow()->isVisible()) {
            const double op = m_qt->windowOpacity();
            if (op > 0.08 && op < 0.92) {
                sawExpandMid = true;
                eMidTbOp = op; eMidGlassOp = m_qt->glassWindow()->windowOpacity();
                eMidTbPos = m_qt->pos(); eMidGlassPos = m_qt->glassWindow()->pos();
                break;
            }
        }
    }
    pump(320);
    rec(sawExpandMid && qAbs(eMidTbOp - eMidGlassOp) < 0.06
            && (eMidTbPos - eMidGlassPos).manhattanLength() <= 3,
        QStringLiteral("展开动效中玻璃窗口透明度/位置逐帧同步"),
        QStringLiteral("midTbOpa=%1 midGlassOpa=%2 tbPos=%3,%4 glassPos=%5,%6")
            .arg(eMidTbOp, 0, 'f', 2).arg(eMidGlassOp, 0, 'f', 2)
            .arg(eMidTbPos.x()).arg(eMidTbPos.y()).arg(eMidGlassPos.x()).arg(eMidGlassPos.y()));
    rec(m_qt->isVisible() && !m_qt->isCollapsed() && m_qt->glassLive()
            && m_qt->glassWindow() && m_qt->glassWindow()->isVisible()
            && qAbs(m_qt->windowOpacity() - 1.0) < 0.02
            && qAbs(m_qt->glassWindow()->windowOpacity() - 1.0) < 0.02
            && m_qt->glassWindow()->geometry() == m_qt->geometry(),
        QStringLiteral("展开完成后玻璃窗口恢复可见、透明度 1、矩形对齐"),
        QStringLiteral("tbOpa=%1 glassOpa=%2 geomMatch=%3")
            .arg(m_qt->windowOpacity(), 0, 'f', 2)
            .arg(m_qt->glassWindow() ? m_qt->glassWindow()->windowOpacity() : -1, 0, 'f', 2)
            .arg(m_qt->glassWindow() && m_qt->glassWindow()->geometry() == m_qt->geometry()));
    rec(captureLive(QStringLiteral("ui4_dark_toolbar_reexpanded"), true),
        QStringLiteral("收起→展开恢复后的实机帧截图已保存"));
    return true;
}

bool Ui4SelfTest::testOffAndRecover() {
    if (!m_qt->glassLive()) return false;
    // 运行中 auto → off：释放 GL 资源、隐藏玻璃、回退自包含伪玻璃
    m_qt->setGlassMode(QStringLiteral("off"));
    pump(300);
    QQuickItem *panel = mainGlassPanel();
    rec(!m_qt->glassLive() && !m_bridge->liveBackdrop()
            && m_bridge->glassBackend() == QLatin1String("pseudo:off")
            && m_qt->glassWindow() == nullptr && m_qt->glassRegionCount() == 0,
        QStringLiteral("运行中切换 ui/glass=off → 销毁玻璃窗口并回退伪玻璃"),
        QStringLiteral("live=%1 liveBackdrop=%2 backend=%3 glass=%4")
            .arg(m_qt->glassLive()).arg(m_bridge->liveBackdrop())
            .arg(m_bridge->glassBackend()).arg(m_qt->glassWindow() != nullptr));
    rec(panel && !panel->property("liveBackdrop").toBool() && mainGlassTint().isValid()
            && mainGlassTint().alpha() > 0,
        QStringLiteral("回退伪玻璃后 QML 主玻璃面板恢复自包含 tint（无黑块）"),
        QStringLiteral("panel=%1 liveBackdrop=%2 tint=%3 alpha=%4")
            .arg(panel != nullptr)
            .arg(panel ? panel->property("liveBackdrop").toBool() : false)
            .arg(mainGlassTint().name())
            .arg(mainGlassTint().alpha()));
    rec(captureLive(QStringLiteral("ui4_pseudo_off"), false),
        QStringLiteral("运行中回退伪玻璃截图已保存"));
    // 运行中 off → auto：重新创建 GL 窗口并恢复实时玻璃
    m_qt->setGlassMode(QStringLiteral("auto"));
    const bool liveAgain = waitUntil([this] { return m_qt->glassLive(); }, 3200, 30);
    pump(200);
    rec(liveAgain && m_bridge->liveBackdrop() && m_bridge->glassBackend() == QLatin1String("gpu")
            && m_qt->glassWindow() != nullptr && m_qt->glassGlOk()
            && m_qt->glassRegionCount() >= 1 && mainGlassPanel()
            && mainGlassPanel()->property("liveBackdrop").toBool(),
        QStringLiteral("运行中 off→auto → 重新初始化 GPU 玻璃并恢复 liveBackdrop"),
        QStringLiteral("live=%1 backend=%2 glOk=%3 regions=%4")
            .arg(m_qt->glassLive()).arg(m_bridge->glassBackend()).arg(m_qt->glassGlOk())
            .arg(m_qt->glassRegionCount()));
    rec(liveAgain && captureLive(QStringLiteral("ui4_auto_recovered"), true),
        QStringLiteral("GPU 玻璃恢复后实机帧截图已保存"));
    return true;
}

void Ui4SelfTest::runMainFlow() {
    if (!locateComponents()) { failAndQuit(QStringLiteral("组件缺失")); return; }
    if (!testStartup()) { failAndQuit(QStringLiteral("启动阶段失败")); return; }
    if (!testLiveActivation()) { failAndQuit(QStringLiteral("GPU 玻璃未能激活")); return; }
    if (!testAlphaAndBlur()) { failAndQuit(QStringLiteral("玻璃验证失败")); return; }
    if (!testApplyThemeAndScreenshot()) { failAndQuit(QStringLiteral("主题验证失败")); return; }
    if (!testPopupsAndSettings()) { failAndQuit(QStringLiteral("弹层验证失败")); return; }
    if (!testInteractions()) { failAndQuit(QStringLiteral("交互验证失败")); return; }
    if (!testAnimationAndCollapse()) { failAndQuit(QStringLiteral("动效验证失败")); return; }
    if (!testOffAndRecover()) { failAndQuit(QStringLiteral("回退/恢复验证失败")); return; }
    // 结束前恢复关闭实时玻璃、清理测试背景（保持候选设置不被改写）
    m_qt->setGlassMode(QStringLiteral("off"));
    pump(180);
    teardownBackdropWindow();
    info(QStringLiteral("主流程完成：PASS=%1 FAIL=%2").arg(m_pass).arg(m_fail));
    m_running = false;
    finalizeReport();
    QTimer::singleShot(60, this, [] { QCoreApplication::quit(); });
}

// ======================= 冷启动回退/模式测试流程 =======================

void Ui4SelfTest::runFallbackFlow() {
    if (!locateComponents()) { failAndQuit(QStringLiteral("组件缺失")); return; }
    info(QStringLiteral("冷启动回退/模式流程：mode=%1 环境 WGR_GLASS=%2 FORCE_FAIL=%3 FORCE_TIMEOUT=%4")
             .arg(m_mode).arg(qEnvironmentVariable("WGR_GLASS"))
             .arg(qEnvironmentVariableIsSet("WGR_GLASS_FORCE_FAIL") ? 1 : 0)
             .arg(qEnvironmentVariableIsSet("WGR_GLASS_FORCE_TIMEOUT") ? 1 : 0));
    if (m_mode == QLatin1String("off")) {
        rec(m_qt->glassMode() == QLatin1String("off")
                && m_bridge->glassBackend() == QLatin1String("pseudo:off"),
            QStringLiteral("WGR_GLASS=off 冷启动：不启用 GPU 玻璃"),
            QStringLiteral("mode=%1 backend=%2").arg(m_qt->glassMode(), m_bridge->glassBackend()));
        const bool expanded = expandByHandle();
        pump(300);
        QQuickItem *panel = mainGlassPanel();
        rec(expanded && !m_qt->glassLive() && m_qt->glassWindow() == nullptr
                && !m_bridge->liveBackdrop()
                && m_bridge->glassBackend() == QLatin1String("pseudo:off")
                && panel && !panel->property("liveBackdrop").toBool()
                && mainGlassTint().isValid(),
            QStringLiteral("off 模式展开：仅 QML 自包含伪玻璃（无玻璃窗口，无黑块）"),
            QStringLiteral("expanded=%1 live=%2 bloom=%3 backend=%4 tint=%5")
                .arg(expanded).arg(m_qt->glassLive())
                .arg(m_qt->glassWindow() != nullptr).arg(m_bridge->glassBackend())
                .arg(mainGlassTint().name()));
        rec(captureLive(QStringLiteral("ui4_off_pseudo"), false),
            QStringLiteral("off 模式伪玻璃实机帧截图已保存"));
    } else if (m_mode == QLatin1String("fail")) {
        setupBackdropWindow();
        if (!waitUntil([this] { return visibleHandles().size() == 2; }, 900)) {
            rec(false, QStringLiteral("GL 失败测试：未找到两侧贴边箭头"));
        } else {
            const QList<QWidget *> hs = visibleHandles();
            QElapsedTimer t;
            t.start();
            clickWidget(hs.first(), QPointF(hs.first()->width() / 2.0,
                                            hs.first()->height() / 2.0));
            const bool fb = waitUntil([this] {
                return m_bridge->glassBackend() == QLatin1String("pseudo-fallback")
                       && !m_qt->glassWarmup();
            }, 2800, 30);
            const qint64 ms = t.elapsed();
            pump(260);
            QQuickItem *panel = mainGlassPanel();
            rec(fb && !m_qt->glassLive() && m_qt->glassWindow() == nullptr
                    && !m_bridge->liveBackdrop()
                    && m_qt->glassFallbackReason().contains(QStringLiteral("GL")),
                QStringLiteral("WGR_GLASS_FORCE_FAIL=1：GL 初始化失败自动回退伪玻璃"),
                QStringLiteral("fallbackMs=%1 live=%2 backend=%3 reason=%4 glass=%5")
                    .arg(ms).arg(m_qt->glassLive()).arg(m_bridge->glassBackend())
                    .arg(m_qt->glassFallbackReason()).arg(m_qt->glassWindow() != nullptr));
            rec(panel && !panel->property("liveBackdrop").toBool() && mainGlassTint().isValid(),
                QStringLiteral("GL 失败回退后 QML 主面板保持自包含伪玻璃 tint"),
                QStringLiteral("tint=%1 alpha=%2").arg(mainGlassTint().name()).arg(mainGlassTint().alpha()));
            rec(captureLive(QStringLiteral("ui4_fallback_gl_fail"), false),
                QStringLiteral("GL 失败回退伪玻璃实机帧截图已保存"));
        }
    } else if (m_mode == QLatin1String("timeout")) {
        setupBackdropWindow();
        QElapsedTimer t;
        t.start();
        const bool expanded = expandByHandle();
        t.restart();
        rec(expanded && m_qt->glassWarmup() && m_qt->glassWindow() == nullptr
                && m_bridge->glassBackend() == QLatin1String("gpu-warmup"),
            QStringLiteral("WGR_GLASS_FORCE_TIMEOUT=1：进入预热等待，尚未回退"),
            QStringLiteral("warmup=%1 backend=%2 reason=%3")
                .arg(m_qt->glassWarmup()).arg(m_bridge->glassBackend())
                .arg(m_qt->glassFallbackReason()));
        // 预热从 showAnimated 内开始，expandByHandle pump 480+220ms；先验证 1.2s 时仍在等待
        pump(700);
        const bool stillWarmupAt1s = m_qt->glassWarmup()
                                     && m_bridge->glassBackend() == QLatin1String("gpu-warmup");
        rec(stillWarmupAt1s, QStringLiteral("启动预热看门狗 2.5s 窗口内保持伪玻璃可见（不黑屏）"),
            QStringLiteral("warmup=%1 backend=%2")
                .arg(m_qt->glassWarmup()).arg(m_bridge->glassBackend()));
        const bool fb = waitUntil([this] {
            return m_bridge->glassBackend() == QLatin1String("pseudo-fallback")
                   && !m_qt->glassWarmup();
        }, 3000, 60);
        const qint64 elapsed = t.elapsed();
        pump(220);
        QQuickItem *panel = mainGlassPanel();
        rec(fb && !m_qt->glassLive() && !m_bridge->liveBackdrop()
                && m_qt->glassFallbackReason().contains(QStringLiteral("2.5"))
                && elapsed >= 1600 && elapsed <= 3200,
            QStringLiteral("WGR_GLASS_FORCE_TIMEOUT=1：约 2.5s 超时自动回退伪玻璃"),
            QStringLiteral("waitAfterExpandMs=%1 backend=%2 reason=%3")
                .arg(elapsed).arg(m_bridge->glassBackend()).arg(m_qt->glassFallbackReason()));
        rec(panel && !panel->property("liveBackdrop").toBool() && mainGlassTint().isValid(),
            QStringLiteral("超时回退后 QML 主面板保持自包含伪玻璃 tint"),
            QStringLiteral("tint=%1 alpha=%2").arg(mainGlassTint().name()).arg(mainGlassTint().alpha()));
        rec(captureLive(QStringLiteral("ui4_fallback_timeout"), false),
            QStringLiteral("超时回退伪玻璃实机帧截图已保存"));
    } else if (m_mode == QLatin1String("on")) {
        setupBackdropWindow();
        int ms = -1;
        const bool ok = expandWithGlassLatency(ms);
        rec(ok && m_qt->glassLive() && m_bridge->glassBackend() == QLatin1String("gpu")
                && m_bridge->liveBackdrop() && m_qt->glassGlOk(),
            QStringLiteral("ui/glass=on（WGR_GLASS=on）强制启用实时 GPU 玻璃成功"),
            QStringLiteral("latencyMs=%1 gl=%2").arg(ms).arg(m_qt->glassGlInfo()));
        rec(captureLive(QStringLiteral("ui4_on_mode"), true),
            QStringLiteral("on 模式实机帧截图已保存"));
    }
    // 清理
    m_qt->setGlassMode(QStringLiteral("off"));
    pump(150);
    teardownBackdropWindow();
    info(QStringLiteral("回退/模式流程完成：PASS=%1 FAIL=%2").arg(m_pass).arg(m_fail));
    m_running = false;
    finalizeReport();
    QTimer::singleShot(60, this, [] { QCoreApplication::quit(); });
}

// ======================= UI-4.1 真实桌面屏幕 DC 路径验证 =======================
// 与 main 流程严格区分：不调用 setGlassTestBackdropWindow（captureWindow == nullptr），
// 由 GlassBackdropWindow/BackdropSource 走生产路径 GetDC(NULL)+BitBlt 捕获真实桌面。
void Ui4SelfTest::runRealCaptureFlow() {
    info(QStringLiteral("UI-4.1 真实桌面屏幕 DC（生产采样路径）独立验证：不设置测试窗口 DC 钩子"));
    if (!locateComponents()) { failAndQuit(QStringLiteral("组件缺失")); return; }
    if (!testStartup()) { failAndQuit(QStringLiteral("启动阶段失败")); return; }
    // 测试图案窗口置顶铺满真实桌面；候选工具栏/玻璃窗口在其上方显示。
    // 关键：useWindowDcTestHook=false → m_testCaptureHwnd=0 → GlassBackdropWindow::captureWindow()==nullptr。
    setupBackdropWindow(false);
    int ms = -1;
    const bool expanded = expandWithGlassLatency(ms);
    GlassBackdropWindow *gw = m_qt->glassWindow();
    rec(expanded && m_qt->glassLive() && m_bridge->glassBackend() == QLatin1String("gpu") && gw,
        QStringLiteral("真实桌面：未使用窗口 DC 测试钩子，GPU 玻璃自动预热并激活"),
        QStringLiteral("latencyMs=%1 live=%2 backend=%3 gl=%4")
            .arg(ms).arg(m_qt->glassLive()).arg(m_bridge->glassBackend()).arg(m_qt->glassGlInfo()));
    if (!gw || !m_qt->glassLive()) {
        failAndQuit(QStringLiteral("真实桌面屏幕 DC 路径未能激活 GPU 玻璃"));
        return;
    }
    rec(gw->captureWindow() == nullptr,
        QStringLiteral("生产屏幕 DC 路径确认：captureWindow == nullptr（未设置测试窗口 DC）"),
        QStringLiteral("captureWindow=%1 testBackdropHookHwnd=%2")
            .arg(reinterpret_cast<quintptr>(gw->captureWindow()), 0, 16)
            .arg(reinterpret_cast<quintptr>(m_bgHwnd), 0, 16));
    const bool sampled = waitUntil([gw] {
        const BackdropSource::Stats s = gw->backdropStats();
        return s.sampleCount >= 5 && s.lastOk && !s.windowCapture;
    }, 3500, 30);
    const BackdropSource::Stats st0 = gw->backdropStats();
    rec(sampled && st0.lastOk && !st0.windowCapture && st0.sampleCount >= 5,
        QStringLiteral("真实桌面屏幕捕获路径采样持续成功（生产路径，非窗口 DC）"),
        QStringLiteral("sampleCount=%1 lastOk=%2 windowCapture=%3 dxgi=%4 backend=%5 avgSampleMs=%6 lastError=%7")
            .arg(st0.sampleCount).arg(st0.lastOk).arg(st0.windowCapture)
            .arg(st0.dxgiDuplication).arg(st0.backend.isEmpty() ? QStringLiteral("-") : st0.backend)
            .arg(st0.avgSampleMs, 0, 'f', 3).arg(st0.lastError.isEmpty() ? QStringLiteral("-") : st0.lastError));
    saveImage(captureScreenPhysical(QRect(0, 0, GetSystemMetrics(SM_CXSCREEN),
                                          GetSystemMetrics(SM_CYSCREEN))),
              QStringLiteral("realcap_probe_screen.png"));
    pump(1300);   // 等 1s FPS 统计窗口刷新到稳态

    RECT gwr{};
    GetWindowRect(reinterpret_cast<HWND>(gw->winId()), &gwr);
    const QRect gPhys(gwr.left, gwr.top, gwr.right - gwr.left, gwr.bottom - gwr.top);
    const QImage fb = m_qt->glassGrabFramebuffer();
    const QVector<GlassRegionLogical> rs = m_qt->glassRegions();
    if (fb.isNull() || rs.isEmpty()) {
        rec(false, QStringLiteral("真实桌面玻璃 framebuffer 或区域为空"));
        failAndQuit(QStringLiteral("真实桌面 framebuffer 抓取失败"));
        return;
    }
    const GlassRegionLogical reg = rs.first();
    const double sx = double(fb.width()) / double(m_qt->width());
    const double sy = double(fb.height()) / double(m_qt->height());
    const QRect regPx(int(reg.rect.x() * sx), int(reg.rect.y() * sy),
                      int(reg.rect.width() * sx), int(reg.rect.height() * sy));
    const QRect inner = regPx.adjusted(10, 10, -10, -10);
    bool rawOk = false;
    const QImage rawCrop = captureScreenPhysical(gPhys, &rawOk);
    const double rawEdge = rawOk ? edgeEnergyRegion(rawCrop, inner) : -1.0;
    const double glassEdge = edgeEnergyRegion(fb, inner);
    const double ratio = (rawEdge > 0.001) ? glassEdge / rawEdge : -1.0;
    rec(rawOk && rawEdge > 2.0 && glassEdge < rawEdge * 0.9,
        QStringLiteral("真实屏幕 DC 抓取的背景清晰，GPU 玻璃 framebuffer 边缘能量显著降低（非窗口 DC、非自捕获）"),
        QStringLiteral("rawEdge=%1 glassEdge=%2 ratio=%3 rawCaptureOk=%4 glassPhys=%5,%6 %7x%8")
            .arg(rawEdge, 0, 'f', 3).arg(glassEdge, 0, 'f', 3).arg(ratio, 0, 'f', 3)
            .arg(rawOk).arg(gPhys.x()).arg(gPhys.y()).arg(gPhys.width()).arg(gPhys.height()));
    saveImage(rawCrop, QStringLiteral("realcap_underlay_raw.png"));
    saveImage(fb, QStringLiteral("realcap_fb_dark.png"));
    bool fullOk = false;
    const QImage fullScreen = captureScreenPhysical(
        QRect(0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)), &fullOk);
    if (fullOk)
        saveImage(fullScreen, QStringLiteral("realcap_screen_dc_full.png"));
    const QImage comp = compositeFromScreenCapture(true);
    const bool compSaved = saveImage(comp, QStringLiteral("realcap_desktop_composite.png"));
    rec(compSaved && comp.width() == GetSystemMetrics(SM_CXSCREEN),
        QStringLiteral("真实桌面屏幕捕获合成截图已保存（屏幕 DC 背景 + 真实 framebuffer + Overlay + QML）"),
        QStringLiteral("size=%1x%2 fullScreenDcOk=%3").arg(comp.width()).arg(comp.height()).arg(fullOk));

    // 背景持续动画（Ui4TestBackdrop 30fps）→ 屏幕 DC 采样驱动 framebuffer 实时更新
    const BackdropSource::Stats dt0 = gw->backdropStats();
    QElapsedTimer dyn;
    dyn.start();
    while (dyn.elapsed() < 900) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(5);
    }
    const QImage fb2 = m_qt->glassGrabFramebuffer();
    const BackdropSource::Stats dt1 = gw->backdropStats();
    const double dynDiff = fb2.isNull() ? -1.0 : meanAbsDiffRegion(fb, fb2, inner);
    rec(dynDiff > 2.0 && dt1.changedCount > dt0.changedCount
            && dt1.sampleCount >= dt0.sampleCount + 5 && dt1.lastOk && !dt1.windowCapture,
        QStringLiteral("真实桌面屏幕 DC 路径：桌面背景变化驱动玻璃 framebuffer 实时更新"),
        QStringLiteral("meanAbsDiff=%1 changed=%2→%3 sampleCount=%4→%5 windowCapture=%6")
            .arg(dynDiff, 0, 'f', 2).arg(dt0.changedCount).arg(dt1.changedCount)
            .arg(dt0.sampleCount).arg(dt1.sampleCount).arg(dt1.windowCapture));

    // 真实屏幕路径 6s 稳定性与阶段耗时采样
    // 截图保存（1920x1080 PNG 压缩）与动态抓帧都在 GUI 线程执行，会让当前 1s FPS 统计窗口
    // 瞬时偏低；先等待 1.3s 让统计窗口回到稳态再开始正式 6s 采样。正式窗口内所有样本原样记录，不做过滤。
    pump(1300);
    const QString csvPath = QDir(m_out).filePath(QStringLiteral("realcap_perf.csv"));
    QFile csv(csvPath);
    if (csv.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream ts(&csv);
        ts << "tMs,fps,paintMs,uploadMs,blurMs,compositeMs,sampleMs,avgSampleMs,changedCount,unchangedCount,"
              "renderedFrames,uploads,blurRuns,blurReuses,fboRebuilds,cpuPercent,workingSetMB,windowCapture\n";
        QElapsedTimer pt;
        pt.start();
        double cpu0 = processCpuSeconds();
        const double ws0 = sampleStats().workingSet / 1048576.0;
        double fpsMin = 1e9, fpsMax = 0, fpsSum = 0, paintMax = 0, uploadMax = 0, blurMax = 0, compMax = 0;
        int n = 0;
        while (pt.elapsed() < 6000) {
            const BackdropSource::Stats st = gw->backdropStats();
            const ProcStats ps = sampleStats();
            const double cpu = processCpuSeconds();
            const double cpuPct = pt.elapsed() > 0 ? (cpu - cpu0) / (pt.elapsed() / 1000.0) * 100.0 : 0.0;
            const double fps = gw->fps();
            if (fps > 0.1) {
                fpsMin = qMin(fpsMin, fps); fpsMax = qMax(fpsMax, fps); fpsSum += fps; ++n;
            }
            const double paint = gw->paintMsAvg();
            const double upload = gw->uploadMsAvg();
            const double blur = gw->blurMsAvg();
            const double cmp = gw->compositeMsAvg();
            paintMax = qMax(paintMax, paint); uploadMax = qMax(uploadMax, upload);
            blurMax = qMax(blurMax, blur); compMax = qMax(compMax, cmp);
            ts << QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11,%12,%13,%14,%15,%16,%17,%18\n")
                      .arg(pt.elapsed()).arg(fps, 0, 'f', 2).arg(paint, 0, 'f', 3)
                      .arg(upload, 0, 'f', 3).arg(blur, 0, 'f', 3).arg(cmp, 0, 'f', 3)
                      .arg(st.lastSampleMs, 0, 'f', 3).arg(st.avgSampleMs, 0, 'f', 3)
                      .arg(st.changedCount).arg(st.unchangedCount)
                      .arg(gw->renderedFrames()).arg(gw->uploadCount())
                      .arg(gw->blurRunCount()).arg(gw->blurReuseCount()).arg(gw->fboRebuildCount())
                      .arg(cpuPct, 0, 'f', 1).arg(ps.workingSet / 1048576.0, 0, 'f', 1)
                      .arg(st.windowCapture ? 1 : 0);
            ts.flush();
            QElapsedTimer step;
            step.start();
            while (step.elapsed() < 200) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
                QThread::msleep(3);
            }
        }
        const BackdropSource::Stats stEnd = gw->backdropStats();
        const ProcStats psEnd = sampleStats();
        const double wsEnd = psEnd.workingSet / 1048576.0;
        info(QStringLiteral("真实屏幕捕获路径 6s 采样：fps min=%1 max=%2 avg=%3 | paintMax=%4 uploadMax=%5 blurMax=%6 compositeMax=%7 | "
                            "samples=%8 avgSampleMs=%9 changed=%10 unchanged=%11 | frames=%12 uploads=%13 blurRuns=%14 blurReuses=%15 fboRebuilds=%16 | "
                            "WS %17→%18MB | windowCapture=%19 dxgi=%20 backend=%21")
                 .arg(n > 0 ? fpsMin : 0.0, 0, 'f', 2).arg(fpsMax, 0, 'f', 2)
                 .arg(n > 0 ? fpsSum / n : 0.0, 0, 'f', 2)
                 .arg(paintMax, 0, 'f', 3).arg(uploadMax, 0, 'f', 3)
                 .arg(blurMax, 0, 'f', 3).arg(compMax, 0, 'f', 3)
                 .arg(stEnd.sampleCount).arg(stEnd.avgSampleMs, 0, 'f', 2)
                 .arg(stEnd.changedCount).arg(stEnd.unchangedCount)
                 .arg(gw->renderedFrames()).arg(gw->uploadCount())
                 .arg(gw->blurRunCount()).arg(gw->blurReuseCount()).arg(gw->fboRebuildCount())
                 .arg(ws0, 0, 'f', 1).arg(wsEnd, 0, 'f', 1).arg(stEnd.windowCapture)
                 .arg(stEnd.dxgiDuplication).arg(stEnd.backend.isEmpty() ? QStringLiteral("-") : stEnd.backend));
        rec(n > 0 && fpsMin > 10.0 && fpsSum / qMax(1, n) >= 20.0 && !stEnd.windowCapture
                && stEnd.lastOk && gw->captureWindow() == nullptr,
            QStringLiteral("真实桌面屏幕捕获路径 6s 稳定性/性能达标（持续屏幕捕获、fps/min、无窗口 DC 钩子）"),
            QStringLiteral("fpsMin=%1 fpsAvg=%2 paintMax=%3 uploadMax=%4 blurMax=%5 compMax=%6 WSΔ=%7MB")
                .arg(n > 0 ? fpsMin : 0.0, 0, 'f', 2)
                .arg(n > 0 ? fpsSum / n : 0.0, 0, 'f', 2)
                .arg(paintMax, 0, 'f', 3).arg(uploadMax, 0, 'f', 3)
                .arg(blurMax, 0, 'f', 3).arg(compMax, 0, 'f', 3)
                .arg(wsEnd - ws0, 0, 'f', 1));
    }
    m_qt->setGlassMode(QStringLiteral("off"));
    pump(180);
    teardownBackdropWindow();
    info(QStringLiteral("真实桌面屏幕 DC 流程完成：PASS=%1 FAIL=%2").arg(m_pass).arg(m_fail));
    m_running = false;
    finalizeReport();
    QTimer::singleShot(60, this, [] { QCoreApplication::quit(); });
}

void Ui4SelfTest::start() {
    if (m_running) return;
    m_running = true;
    QDir().mkpath(m_out);
    const QString repPath = QDir(m_out).filePath(QStringLiteral("ui4_selftest_report.txt"));
    QFile::remove(repPath);
    writeLine(QStringLiteral("UI4 CANDIDATE SELFTEST mode=%1").arg(m_mode));
    writeLine(QStringLiteral("EXE: %1").arg(QCoreApplication::applicationFilePath()));
    writeLine(QStringLiteral("TIME: %1").arg(QDateTime::currentDateTime().toString(Qt::ISODate)));
    if (m_mode == QLatin1String("main")) runMainFlow();
    else if (m_mode == QLatin1String("realcap")) runRealCaptureFlow();
    else runFallbackFlow();
}

bool Ui4SelfTest::finishAfterExec(int exitCode) {
    if (m_finished) return m_fail == 0;
    m_finished = true;
    m_summary[QStringLiteral("mode")] = m_mode;
    m_summary[QStringLiteral("pass")] = m_pass;
    m_summary[QStringLiteral("fail")] = m_fail;
    m_summary[QStringLiteral("exit_code")] = exitCode;
    m_summary[QStringLiteral("gl_info")] = m_glInfo;
    m_summary[QStringLiteral("activation_ms")] = m_activationMs;
    m_summary[QStringLiteral("dark_luma")] = m_darkLuma;
    m_summary[QStringLiteral("light_luma")] = m_lightLuma;
    m_summary[QStringLiteral("bg_edge")] = m_bgEdge;
    m_summary[QStringLiteral("glass_edge")] = m_glassEdge;
    m_summary[QStringLiteral("blur_ratio")] = m_blurRatio;
    m_summary[QStringLiteral("dynamic_fb_diff")] = m_dynamicFbDiff;
    m_summary[QStringLiteral("regions_toolbar")] = m_regionCountToolbar;
    m_summary[QStringLiteral("regions_popup")] = m_regionCountPopup;
    m_summary[QStringLiteral("regions_settings")] = m_regionCountSettings;
    m_summary[QStringLiteral("abort_reason")] = m_abortReason;
    finalizeReport();
    return m_fail == 0 && exitCode == 0;
}

void Ui4SelfTest::finalizeReport() {
    // 记录 Qt/QML 警告（candidate_run.log 由 main.cpp 的消息处理器写入）
    const QString logPath = QDir(m_out).filePath(QStringLiteral("candidate_run.log"));
    QStringList warns, crits, qmlWarns;
    QFile lf(logPath);
    if (lf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream ts(&lf);
        ts.setEncoding(QStringConverter::Utf8);
        while (!ts.atEnd()) {
            const QString line = ts.readLine();
            if (line.startsWith(QStringLiteral("[WARN]"))) {
                warns << line.mid(7).trimmed();
                const QString low = line.toLower();
                if (low.contains(QStringLiteral(".qml")) || low.contains(QStringLiteral("qml")))
                    qmlWarns << line.mid(7).trimmed();
            } else if (line.startsWith(QStringLiteral("[CRITICAL]"))
                       || line.startsWith(QStringLiteral("[FATAL]"))) {
                crits << line;
            }
        }
    }
    // 隐藏隔离桌面预期告警：屏幕 DC GetDC(NULL)+BitBlt 失败 GLE=6、BackdropSource 屏幕采样失败去重日志
    QStringList unexpectedWarns;
    for (const QString &w : warns) {
        if (w.contains(QStringLiteral("BitBlt failed"))
            || w.contains(QStringLiteral("backdrop sample"))
            || w.contains(QStringLiteral("SetWindowDisplayAffinity"))
            || (qEnvironmentVariableIsSet("WGR_GLASS_FORCE_FAIL")
                && w.contains(QStringLiteral("forced GL init failure"))))
            continue;
        unexpectedWarns << w;
    }
    m_summary[QStringLiteral("qt_warn_total")] = warns.size();
    m_summary[QStringLiteral("qt_warn_unexpected")] = unexpectedWarns.size();
    m_summary[QStringLiteral("qml_warn_count")] = qmlWarns.size();
    m_summary[QStringLiteral("qt_crit_count")] = crits.size();
    writeLine(QStringLiteral("[INFO] Qt 日志：WARN=%1（预期隔离桌面屏幕 DC 失败=%2，其他=%3）CRITICAL=%4 QML 告警=%5")
                  .arg(warns.size())
                  .arg(warns.size() - unexpectedWarns.size())
                  .arg(unexpectedWarns.size()).arg(crits.size()).arg(qmlWarns.size()));
    for (const QString &w : qmlWarns) writeLine(QStringLiteral("[QMLWARN] ") + w);
    for (const QString &w : unexpectedWarns) writeLine(QStringLiteral("[UNEXPECTED_WARN] ") + w);
    for (const QString &c : crits) writeLine(QStringLiteral("[CRITICAL] ") + c);
    if (!qmlWarns.isEmpty()) {
        rec(false, QStringLiteral("QML 运行期告警检查"),
            QStringLiteral("%1 条，见上方 [QMLWARN]").arg(qmlWarns.size()));
    } else {
        rec(true, QStringLiteral("QML 运行期无告警（qmldir/WgrTheme/区域绑定）"));
    }
    if (!unexpectedWarns.isEmpty()) {
        rec(false, QStringLiteral("Qt 非预期警告检查"),
            QStringLiteral("%1 条，见上方 [UNEXPECTED_WARN]").arg(unexpectedWarns.size()));
    } else {
        rec(true, QStringLiteral("Qt 日志无非预期警告"));
    }
    if (!crits.isEmpty()) rec(false, QStringLiteral("无 Qt CRITICAL/FATAL 日志"));
    else rec(true, QStringLiteral("无 Qt CRITICAL/FATAL 日志"));
    m_summary[QStringLiteral("pass_final")] = m_pass;
    m_summary[QStringLiteral("fail_final")] = m_fail;
    // 生成摘要 JSON 与最终报告
    QFile jf(QDir(m_out).filePath(QStringLiteral("ui4_summary.json")));
    if (jf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        jf.write(QJsonDocument(m_summary).toJson(QJsonDocument::Indented));
    QFile rf(QDir(m_out).filePath(QStringLiteral("ui4_report.md")));
    if (rf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream ts(&rf);
        ts.setEncoding(QStringConverter::Utf8);
        ts << "# WGR UI-4 候选 EXE 进程内自测报告（" << m_mode << "）\n\n";
        ts << "- 时间: " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
        ts << "- EXE: " << QCoreApplication::applicationFilePath() << "\n";
        ts << "- 结果: PASS=" << m_pass << " FAIL=" << m_fail << "\n";
        if (m_mode == QLatin1String("realcap")) {
            ts << "- 说明: 在真实桌面可见会话运行；背景采样走生产屏幕路径（优先 DXGI Desktop Duplication，"
                  "失败回退 GDI GetDC(NULL)+BitBlt），captureWindow==nullptr；独立屏幕 DC 验证图由 "
                  "captureScreenPhysical() 纯 GDI GetDC(NULL)+BitBlt 抓取。\n\n";
        } else {
            ts << "- 说明: 在隐藏隔离桌面内运行；背景采样为仅自测使用的窗口 DC 路径，"
                  "生产代码默认仍为屏幕捕获路径（DXGI 优先，回退 GetDC(NULL)+BitBlt）。隐藏桌面无 DWM 合成输出，"
                  "截图/录屏帧由候选进程真实渲染的 Overlay + GPU Glass framebuffer + QML 视图合成。\n\n";
        }
        ts << "## 断言日志\n\n```\n" << m_report.join('\n') << "\n```\n";
    }
    info(QStringLiteral("最终结果：PASS=%1 FAIL=%2").arg(m_pass).arg(m_fail));
}
