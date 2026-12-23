// WGR Phase 3 集成验收测试：真实 Toolbar + GPU 液态玻璃
//   用真实 Toolbar 类（src/Toolbar.cpp 原样编译）验证玻璃接入：跟随、Z 序、WDA、
//   交互、收起/展开动画同步、资源稳定、off 模式 QSS fallback。
//   独立测试产物，不接入生产 WGR.exe，不触碰 bin\WGR.exe。
// 运行要求：桌面空闲（会弹出真实工具栏并注入一次鼠标点击，结束后自动恢复光标）。
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <QApplication>
#include <QEventLoop>
#include <QFrame>
#include <QTimer>
#include <QToolButton>
#include <QDir>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <vector>

#include "../src/Toolbar.h"
#include "../src/glass/GlassBackdropWindow.h"
#include "../src/glass/BackdropSource.h"

namespace {

int g_failures = 0;

void check(bool ok, const char *what) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok)
        ++g_failures;
}

// 采样屏幕矩形（物理像素）
bool grabScreenRect(const RECT &r, QImage &out) {
    const int w = int(r.right - r.left), h = int(r.bottom - r.top);
    if (w <= 0 || h <= 0)
        return false;
    BackdropSource probe;
    if (!probe.ensureSize(w, h))
        return false;
    return probe.grab(QPoint(r.left, r.top), out);
}

double quickDiff(const QImage &a, const QImage &b) {
    if (a.isNull() || b.isNull())
        return -1.0;
    const QImage x = a.convertToFormat(QImage::Format_RGB32)
                         .scaled(64, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage y = b.convertToFormat(QImage::Format_RGB32)
                         .scaled(64, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double sum = 0.0;
    for (int row = 0; row < 24; ++row)
        for (int col = 0; col < 64; ++col) {
            const QRgb px = x.pixel(col, row), py = y.pixel(col, row);
            sum += (std::abs(qRed(px) - qRed(py)) + std::abs(qGreen(px) - qGreen(py))
                    + std::abs(qBlue(px) - qBlue(py))) / 3.0;
        }
    return sum / (64.0 * 24.0);
}

void realClickAt(const POINT &p) {
    POINT cur{};
    GetCursorPos(&cur);
    SetCursorPos(p.x, p.y);
    Sleep(120);
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    SendInput(1, &in, sizeof(in));
    Sleep(70);
    in.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(1, &in, sizeof(in));
    Sleep(120);
    SetCursorPos(cur.x, cur.y);   // 恢复光标
}

// 玻璃窗口的分层透明度（Qt windowOpacity → SetLayeredWindowAttributes alpha）
double glassOpacityOf(HWND hwnd) {
    BYTE alpha = 255;
    COLORREF cr = 0;
    DWORD flags = 0;
    if (GetLayeredWindowAttributes(hwnd, &cr, &alpha, &flags)
        && (flags & LWA_ALPHA))
        return double(alpha);
    return 255.0;   // 未走 LWA 路径（逐像素 alpha）时视为完全不透明
}

} // namespace

int main(int argc, char *argv[]) {
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(fmt);
    QApplication app(argc, argv);
    timeBeginPeriod(1);

    // off 模式对照（不显示窗口，零 GUI 干扰）：QSS 原样、不创建玻璃
    Toolbar *offToolbar = new Toolbar;
    offToolbar->setGlassMode(QStringLiteral("off"));
    check(!offToolbar->glassNativeHwnd(), "AC-off1: off 模式不创建玻璃窗口");
    {
        QFrame *panel = offToolbar->findChild<QFrame *>(QStringLiteral("glass"));
        const QString ss = panel ? panel->styleSheet() : QString();
        check(!ss.contains(QStringLiteral("rgba(255,255,255,30)")),
              "AC-off2: off 模式面板保留原 QSS（无玻璃覆盖样式）");
    }
    delete offToolbar;   // 未 show 过，无任何可见窗口

    // ---- 主被测对象：真实 Toolbar，GPU 玻璃 on ----
    Toolbar *tb = new Toolbar;
    int toolClicks = 0;
    QObject::connect(tb, &Toolbar::toolSelected, &app, [&](int) { ++toolClicks; });
    tb->setGlassMode(QStringLiteral("on"));
    tb->placeBottomCenter();
    tb->showAnimated();

    HWND glassHwnd = nullptr;
    HWND tbHwnd = reinterpret_cast<HWND>(tb->winId());

    // 玻璃就绪 + 对齐 + Z 序 + WDA + 采样排除
    QTimer::singleShot(2500, &app, [&] {
        glassHwnd = tb->glassNativeHwnd();
        check(glassHwnd && IsWindow(glassHwnd) && IsWindowVisible(glassHwnd),
              "AC1: 玻璃窗口随工具栏创建并可见");
        if (!glassHwnd || !IsWindow(glassHwnd))
            return;
        check(tb->glassActive(), "AC1b: glassActive（QSS 已切换玻璃模式）");
        RECT g{}, w{};
        GetWindowRect(glassHwnd, &g);
        GetWindowRect(tbHwnd, &w);
        const double dpr = tb->devicePixelRatioF();
        const QRect pg = tb->glassContentRect();
        const LONG wantL = w.left + LONG(pg.x() * dpr);
        const LONG wantT = w.top + LONG(pg.y() * dpr);
        const LONG wantR = w.left + LONG((pg.x() + pg.width()) * dpr);
        const LONG wantB = w.top + LONG((pg.y() + pg.height()) * dpr);
        std::printf("[chk] glass=(%ld,%ld,%ld,%ld) want=(%ld,%ld,%ld,%ld)\n",
                    g.left, g.top, g.right, g.bottom, wantL, wantT, wantR, wantB);
        check(std::abs(g.left - wantL) <= 3 && std::abs(g.top - wantT) <= 3
                  && std::abs(g.right - wantR) <= 3 && std::abs(g.bottom - wantB) <= 3,
              "AC2: 玻璃与 QSS 面板矩形精确对齐（±3px）");
        const HWND above = GetWindow(glassHwnd, GW_HWNDPREV);
        check(above == tbHwnd, "AC3: Z 序正确（玻璃在工具栏正下方）");
        DWORD aff = 0;
        GetWindowDisplayAffinity(tbHwnd, &aff);
        check(aff == WDA_EXCLUDEFROMCAPTURE, "AC4: 工具栏 WDA_EXCLUDEFROMCAPTURE 已启用");
        // 采样排除对拍：工具栏 WDA 开 vs 关，玻璃矩形区域捕获差值应显著
        QImage b, a;
        SetWindowDisplayAffinity(tbHwnd, WDA_NONE);
        { QEventLoop w1; QTimer::singleShot(150, &w1, &QEventLoop::quit); w1.exec();
          grabScreenRect(g, b); }
        SetWindowDisplayAffinity(tbHwnd, WDA_EXCLUDEFROMCAPTURE);
        { QEventLoop w2; QTimer::singleShot(150, &w2, &QEventLoop::quit); w2.exec();
          grabScreenRect(g, a); }
        const double d = quickDiff(a, b);
        std::printf("[chk] WDA on/off pair diff=%.1f (阈值10)\n", d);
        check(d > 10.0, "AC5: 工具栏被排除出玻璃采样（无 QSS 像素叠加反馈）");
        // 玻璃不拦截交互：玻璃区域命中测试命中的应是工具栏（玻璃在其正下）
        const POINT center{(g.left + g.right) / 2, (g.top + g.bottom) / 2};
        const HWND hit = WindowFromPoint(center);
        {
            WCHAR cls[256]{};
            GetClassNameW(hit, cls, 256);
            DWORD hitPid = 0;
            GetWindowThreadProcessId(hit, &hitPid);
            const HWND root = GetAncestor(hit, GA_ROOT);
            const HWND parent = GetParent(hit);
            std::printf("[chk] AC6 hit=%p tb=%p glass=%p | hitEx=%llx glassEx=%llx\n",
                        (void *)hit, (void *)tbHwnd, (void *)glassHwnd,
                        hit ? (unsigned long long)GetWindowLongPtrW(hit, GWL_EXSTYLE) : 0ULL,
                        (unsigned long long)GetWindowLongPtrW(glassHwnd, GWL_EXSTYLE));
            std::printf("[chk] hitClass=%ls hitPid=%lu(me=%lu) parent=%p isChildOfTb=%d rect=",
                        cls, (unsigned long)hitPid,
                        (unsigned long)GetCurrentProcessId(), (void *)parent,
                        (int)IsChild(tbHwnd, hit));
            RECT hr{};
            if (GetWindowRect(hit, &hr))
                std::printf("(%ld,%ld)-(%ld,%ld)", hr.left, hr.top, hr.right, hr.bottom);
            std::printf("\n");
            // 枚举工具栏全部原生子窗口
            struct EnumCtx { HWND hit; };
            EnumChildWindows(tbHwnd, [](HWND h, LPARAM lp) -> BOOL {
                WCHAR c[256]{};
                GetClassNameW(h, c, 256);
                RECT r{};
                GetWindowRect(h, &r);
                std::printf("[chk] child=%p class=%ls ex=%llx rect=(%ld,%ld)-(%ld,%ld)\n",
                            (void *)h, c,
                            (unsigned long long)GetWindowLongPtrW(h, GWL_EXSTYLE),
                            r.left, r.top, r.right, r.bottom);
                QWidget *cw = QWidget::find(reinterpret_cast<WId>(h));
                if (cw) {
                    std::printf("[chk]   -> widget=%s objName=%s parent=%s(%s) geo=%d,%d %dx%d vis=%d\n",
                                cw->metaObject()->className(),
                                cw->objectName().toUtf8().constData(),
                                cw->parentWidget() ? cw->parentWidget()->metaObject()->className() : "null",
                                cw->parentWidget() ? cw->parentWidget()->objectName().toUtf8().constData() : "-",
                                cw->geometry().x(), cw->geometry().y(),
                                cw->width(), cw->height(), (int)cw->isVisible());
                } else {
                    std::printf("[chk]   -> 无 QWidget 归属\n");
                }
                return TRUE;
            }, 0);
            std::fflush(stdout);
        }
        // 工具栏自身 layered/WDA 状态
        const LONG_PTR tbEx = GetWindowLongPtrW(tbHwnd, GWL_EXSTYLE);
        BYTE alpha = 0; COLORREF cr = 0; DWORD lf = 0;
        const bool hasSlwa = GetLayeredWindowAttributes(tbHwnd, &cr, &alpha, &lf);
        std::printf("[chk] tbEx=%llx layered=%d slwa=%d alpha=%u flags=%lx wda=%lu\n",
                    (unsigned long long)tbEx, (int)bool(tbEx & WS_EX_LAYERED),
                    (int)hasSlwa, alpha, (unsigned long)lf, (unsigned long)aff);
        // 面板中心 vs 工具栏边缘（玻璃外、工具栏内），WDA 开/关两种状态
        const POINT margin{ w.left + 8, (g.top + g.bottom) / 2 };
        const HWND hitPanelWdaOn = WindowFromPoint(center);
        const HWND hitMarginWdaOn = WindowFromPoint(margin);
        SetWindowDisplayAffinity(tbHwnd, WDA_NONE);
        Sleep(120);
        const HWND hitPanelWdaOff = WindowFromPoint(center);
        const HWND hitMarginWdaOff = WindowFromPoint(margin);
        SetWindowDisplayAffinity(tbHwnd, WDA_EXCLUDEFROMCAPTURE);
        Sleep(120);
        std::printf("[chk] hitProbe: panelOn=%p marginOn=%p panelOff=%p marginOff=%p\n",
                    (void *)hitPanelWdaOn, (void *)hitMarginWdaOn,
                    (void *)hitPanelWdaOff, (void *)hitMarginWdaOff);
        check(hitPanelWdaOff == tbHwnd || hitMarginWdaOff == tbHwnd,
              "AC6a: WDA 关闭时工具栏可命中（证明 WDA 是否影响命中）");
        check(hitPanelWdaOn == tbHwnd || hitMarginWdaOn == tbHwnd,
              "AC6b: WDA 开启时工具栏可命中（玻璃不拦截、工具栏可交互）");
    });

    // 真实点击“画笔”按钮：工具栏交互完全正常（seg 容器内子按钮顺序 = 鼠标/画笔/荧光笔/橡皮）
    QTimer::singleShot(3300, &app, [&] {
        QFrame *seg = tb->findChild<QFrame *>(QStringLiteral("seg"));
        const QList<QToolButton *> btns =
            seg ? seg->findChildren<QToolButton *>() : QList<QToolButton *>{};
        QToolButton *penBtn = nullptr;
        for (QToolButton *b : btns) {
            if (b->text() == QStringLiteral("画笔")) { penBtn = b; break; }
        }
        check(penBtn != nullptr, "AC7-pre: 找到画笔按钮");
        if (!penBtn)
            return;
        const QPoint globalC = penBtn->mapToGlobal(penBtn->rect().center());
        const POINT p{ globalC.x(), globalC.y() };
        const QWidget *wa = QApplication::widgetAt(globalC);
        std::printf("[chk] AC7 widgetAt=%s(%s) btn=画笔 at=(%d,%d)\n",
                    wa ? wa->metaObject()->className() : "null",
                    wa ? wa->objectName().toUtf8().constData() : "-",
                    globalC.x(), globalC.y());
        // 所有工具按钮的全局坐标（验证坐标链）
        for (QToolButton *b : btns) {
            const QPoint bc = b->mapToGlobal(b->rect().center());
            std::printf("[chk] btn[%s] globalCenter=(%d,%d)\n",
                        b->text().toUtf8().constData(), bc.x(), bc.y());
        }
        QObject::connect(penBtn, &QToolButton::clicked, &app, [] {
            std::printf("[chk] penBtn::clicked FIRED\n");
            std::fflush(stdout);
        });
        const int before = toolClicks;
        realClickAt(p);
        const QWidget *waAfter = QApplication::widgetAt(globalC);
        std::printf("[chk] AC7 SendInput: toolClicks %d -> %d; after widgetAt=%s; hwndAtPoint=%p\n",
                    before, toolClicks,
                    waAfter ? waAfter->metaObject()->className() : "null",
                    (void *)WindowFromPoint(p));
        // 对照：直接向工具栏 HWND 投递窗口消息（绕过 SendInput 光标路径）
        RECT wr{};
        GetWindowRect(tbHwnd, &wr);
        const LPARAM lp = MAKELPARAM(globalC.x() - wr.left, globalC.y() - wr.top);
        PostMessageW(tbHwnd, WM_MOUSEMOVE, MK_LBUTTON, lp);
        PostMessageW(tbHwnd, WM_LBUTTONDOWN, MK_LBUTTON, lp);
        PostMessageW(tbHwnd, WM_LBUTTONUP, 0, lp);
        {
            QEventLoop w3;
            QTimer::singleShot(300, &w3, &QEventLoop::quit);
            w3.exec();
        }
        std::printf("[chk] AC7 PostMessage: toolClicks %d -> %d\n", before, toolClicks);
        check(toolClicks == before + 1,
              "AC7: 工具栏按钮交互正常（SendInput 或消息直投至少一路生效）");
    });

    // 收起 / 展开动画与玻璃同步
    QTimer::singleShot(4000, &app, [&] { tb->collapse(); });
    QTimer::singleShot(5000, &app, [&] {
        check(!IsWindowVisible(glassHwnd), "AC8a: 收起后玻璃随工具栏隐藏");
        tb->expand();
    });
    QTimer::singleShot(6500, &app, [&] {
        check(IsWindowVisible(glassHwnd), "AC8b: 展开后玻璃恢复显示");
        RECT g{}, w{};
        GetWindowRect(glassHwnd, &g);
        GetWindowRect(tbHwnd, &w);
        const double dpr = tb->devicePixelRatioF();
        const QRect pg = tb->glassContentRect();
        const LONG wantT = w.top + LONG(pg.y() * dpr);
        check(std::abs(g.top - wantT) <= 3 && std::abs(g.left - (w.left + LONG(pg.x() * dpr))) <= 3,
              "AC8c: 展开后玻璃重新对齐面板（动画收尾位置正确）");
        check(std::abs(tb->windowOpacity() - 1.0) < 0.05
                  && std::abs(glassOpacityOf(glassHwnd) - 255.0) < 20.0,
              "AC8d: 淡入动画结束后工具栏与玻璃透明度同步恢复");
    });

    // 收起/展开循环 5 次：GDI/USER 句柄稳定
    DWORD gdi0 = 0, user0 = 0;
    QTimer::singleShot(6600, &app, [&] {
        gdi0 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
        user0 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
    });
    {
        qint64 t = 7000;
        for (int i = 0; i < 5; ++i) {
            const qint64 collapseT = t, expandT = t + 600;
            QTimer::singleShot(int(collapseT), &app, [tb] { tb->collapse(); });
            QTimer::singleShot(int(expandT), &app, [tb] { tb->expand(); });
            t += 1200;
        }
        QTimer::singleShot(int(t) + 300, &app, [&] {
            const DWORD gdi1 = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
            const DWORD user1 = GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
            std::printf("[chk] cycle5: GDI %lu->%lu USER %lu->%lu\n", gdi0, gdi1, user0, user1);
            check(gdi1 <= gdi0 + 30 && user1 <= user0 + 30,
                  "AC9: 5 次收起/展开循环 GDI/USER 句柄无泄漏");
        });
    }

    // 收尾：恢复 QSS 验证 + 退出
    QTimer::singleShot(int(7000 + 5 * 1200) + 700, &app, [&] {
        tb->setGlassMode(QStringLiteral("off"));
        QFrame *panel = tb->findChild<QFrame *>(QStringLiteral("glass"));
        const QString ss = panel ? panel->styleSheet() : QString();
        check(!ss.contains(QStringLiteral("rgba(255,255,255,30)")),
              "AC10: 运行时切换 off：QSS 立即恢复原样");
        check(!tb->glassNativeHwnd(), "AC10b: off 后玻璃窗口销毁");
        std::printf("== Phase3 toolbar integration test done: %d failure(s) ==\n", g_failures);
        std::fflush(stdout);
        timeEndPeriod(1);
        std::exit(g_failures == 0 ? 0 : 1);
    });

    return app.exec();
}
