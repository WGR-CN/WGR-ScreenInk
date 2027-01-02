// WGR - Writing Glass Realtime | GPL-3.0-or-later
// UI-3 最终候选 EXE 进程内自测实现（见 Ui3SelfTest.h）。
#include "Ui3SelfTest.h"

#include "Common.h"
#include "MainWindow.h"
#include "MajorUpdateDialog.h"
#include "Overlay.h"
#include "QmlToolbar.h"
#include "ToolbarShell.h"
#include "WgrBridge.h"

#include <QAction>
#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QScreen>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QVariant>
#include <QtMath>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

namespace {

class DummySlideshowWindow : public QWidget {
public:
    explicit DummySlideshowWindow(QWidget *parent = nullptr) : QWidget(parent) {
        setWindowTitle(QStringLiteral("PowerPoint 幻灯片放映"));
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setGeometry(60, 40, 720, 460);
    }
};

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

Ui3SelfTest::Ui3SelfTest(MainWindow *mw, const QString &outDir, bool resumeMode,
                         QObject *parent)
    : QObject(parent), m_w(mw), m_out(outDir), m_resume(resumeMode) {}

Ui3SelfTest::~Ui3SelfTest() = default;

void Ui3SelfTest::writeLine(const QString &line) {
    m_report << line;
    qInfo().noquote() << line;
    QFile f(QDir(m_out).filePath(QStringLiteral("ui3_selftest_report.txt")));
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts.setEncoding(QStringConverter::Utf8);
        ts << line << "\n";
    }
}

void Ui3SelfTest::rec(bool ok, const QString &name, const QString &detail) {
    if (ok) ++m_pass; else ++m_fail;
    QString line = QStringLiteral("[%1] %2").arg(ok ? QStringLiteral("PASS")
                                                     : QStringLiteral("FAIL"), name);
    if (!detail.isEmpty()) line += QStringLiteral(" | ") + detail;
    writeLine(line);
}

void Ui3SelfTest::info(const QString &text) {
    writeLine(QStringLiteral("[INFO] ") + text);
}

void Ui3SelfTest::pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

void Ui3SelfTest::failAndQuit(const QString &why) {
    m_abortReason = why;
    rec(false, QStringLiteral("测试中止"), why);
    m_running = false;
    if (QCoreApplication::instance()) QCoreApplication::quit();
}

bool Ui3SelfTest::effVisible(QQuickItem *it) const {
    if (!it) return false;
    for (QQuickItem *p = it; p; p = p->parentItem()) {
        if (!p->isVisible() || p->opacity() <= 0.001) return false;
    }
    return true;
}

void Ui3SelfTest::collectItems(QQuickItem *it, QList<QQuickItem *> &out,
                               bool visibleOnly) const {
    if (!it) return;
    if (!visibleOnly || effVisible(it)) out << it;
    for (QQuickItem *c : it->childItems()) collectItems(c, out, visibleOnly);
}

QQuickItem *Ui3SelfTest::findItem(const std::function<bool(QQuickItem *)> &pred,
                                  bool visibleOnly) const {
    if (!m_root) return nullptr;
    QList<QQuickItem *> all;
    collectItems(m_root, all, visibleOnly);
    for (QQuickItem *it : all) {
        if (pred(it)) return it;
    }
    return nullptr;
}

QList<QQuickItem *> Ui3SelfTest::findAllItems(
    const std::function<bool(QQuickItem *)> &pred, bool visibleOnly) const {
    QList<QQuickItem *> out;
    if (!m_root) return out;
    QList<QQuickItem *> all;
    collectItems(m_root, all, visibleOnly);
    for (QQuickItem *it : all) {
        if (pred(it)) out << it;
    }
    return out;
}

QQuickItem *Ui3SelfTest::findTip(const QString &tip) const {
    return findItem([&](QQuickItem *it) {
        return it->property("tip").toString() == tip && it->width() >= 24;
    });
}

QQuickItem *Ui3SelfTest::findText(const QString &text, bool exact) const {
    return findItem([&](QQuickItem *it) {
        const QString t = it->property("text").toString();
        return exact ? (t == text) : t.startsWith(text);
    });
}

QQuickItem *Ui3SelfTest::findIconButton(const QString &icon) const {
    return findItem([&](QQuickItem *it) {
        return it->property("icon").toString() == icon
               && it->property("tip").toString().isEmpty()
               && qRound(it->width()) == 40 && qRound(it->height()) == 40;
    });
}

QQuickItem *Ui3SelfTest::findSlider() const {
    return findItem([](QQuickItem *it) {
        return it->property("from").isValid() && it->property("to").isValid()
               && qRound(it->height()) == 24 && it->width() >= 100;
    });
}

QList<QQuickItem *> Ui3SelfTest::findSwitches() const {
    QList<QQuickItem *> list = findAllItems([](QQuickItem *it) {
        return it->property("checked").isValid()
               && qRound(it->width()) == 39 && qRound(it->height()) == 24;
    });
    std::sort(list.begin(), list.end(), [](QQuickItem *a, QQuickItem *b) {
        const QPointF pa = a->mapToScene(QPointF(0, 0));
        const QPointF pb = b->mapToScene(QPointF(0, 0));
        if (qAbs(pa.y() - pb.y()) > 2.0) return pa.y() < pb.y();
        return pa.x() < pb.x();
    });
    return list;
}

QColor Ui3SelfTest::mainGlassTint() const {
    QQuickItem *p = findItem([](QQuickItem *it) {
        return it->property("tint").isValid() && it->property("backdropSource").isValid()
               && it->width() >= 500 && it->width() <= 600 && qRound(it->height()) == 56;
    });
    return p ? p->property("tint").value<QColor>() : QColor();
}

QQuickItem *Ui3SelfTest::findColorSwatch(const QColor &c, int size) const {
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

QList<QColor> Ui3SelfTest::recentDotColors() const {
    QList<QColor> out;
    QList<QQuickItem *> dots = findAllItems([](QQuickItem *it) {
        return qRound(it->width()) == 24 && qRound(it->height()) == 24
               && qAbs(it->property("radius").toReal() - 12.0) < 0.1
               && it->property("color").isValid();
    });
    for (QQuickItem *d : dots) out << d->property("color").value<QColor>();
    return out;
}

int Ui3SelfTest::countVisibleText(const QString &text) const {
    return findAllItems([&](QQuickItem *it) {
        return it->property("text").toString() == text;
    }).size();
}

QList<QWidget *> Ui3SelfTest::visibleHandles() const {
    QList<QWidget *> hs;
    for (QWidget *w : QApplication::topLevelWidgets()) {
        if (w->isVisible() && w->width() == 20 && w->height() == 72) hs << w;
    }
    std::sort(hs.begin(), hs.end(), [](QWidget *a, QWidget *b) {
        return a->x() < b->x();
    });
    return hs;
}

bool Ui3SelfTest::clickQuickItemAt(QQuickItem *it, const QPointF &local) {
    if (!it || !effVisible(it) || !m_view) return false;
    // QQuickWidget 将输入事件先交给 QWidget 层，再由其内部转发到离屏 QQuickWindow；
    // 直接向 quickWindow sendEvent 不会进入 TapHandler/MouseArea 命中测试，
    // 因此在进程内把合成 QMouseEvent 发给 QQuickWidget（坐标使用场景/控件坐标）。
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

bool Ui3SelfTest::clickQuickItem(QQuickItem *it) {
    if (!it) return false;
    return clickQuickItemAt(it, QPointF(it->width() / 2.0, it->height() / 2.0));
}

bool Ui3SelfTest::clickWidget(QWidget *w, const QPointF &local) {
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

void Ui3SelfTest::overlayMouse(QEvent::Type type, const QPointF &pos,
                               Qt::MouseButton button, Qt::MouseButtons buttons) {
    if (!m_overlay) return;
    const QPointF gp(m_overlay->mapToGlobal(pos.toPoint()));
    QMouseEvent ev(type, pos, gp, button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(m_overlay, &ev);
}

void Ui3SelfTest::drawStroke(const QVector<QPointF> &pts, bool) {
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

bool Ui3SelfTest::clickHandle(QWidget *h) {
    if (!h) return false;
    const bool ok = clickWidget(h, QPointF(h->width() / 2.0, h->height() / 2.0));
    pump(460);
    return ok;
}

bool Ui3SelfTest::expandByHandle() {
    if (!m_qt || !m_qt->isCollapsed()) return m_qt && m_qt->isVisible();
    if (!waitUntil([this] { return visibleHandles().size() == 2; }, 800)) {
        return false;
    }
    const QList<QWidget *> hs = visibleHandles();
    if (hs.isEmpty()) return false;
    const bool clicked = clickHandle(hs.first());
    waitUntil([this] { return m_qt->isVisible() && !m_qt->isCollapsed(); }, 800);
    pump(200);
    return clicked && m_qt->isVisible() && !m_qt->isCollapsed();
}

bool Ui3SelfTest::collapseByToolbarButton() {
    if (!m_qt) return false;
    if (m_qt->isCollapsed()) return true;
    QQuickItem *btn = findTip(QStringLiteral("收起工具栏"));
    const bool clicked = clickQuickItem(btn);
    waitUntil([this] { return m_qt->isCollapsed() && !m_qt->isVisible(); }, 900);
    pump(220);
    return clicked && m_qt->isCollapsed() && !m_qt->isVisible();
}

bool Ui3SelfTest::openPopupByTip(const QString &tip, const QString &expectedPopup) {
    QQuickItem *btn = findTip(tip);
    if (!btn) return false;
    const bool clicked = clickQuickItem(btn);
    waitUntil([this, &expectedPopup] {
        return m_bridge && m_bridge->popupOpen() == expectedPopup;
    }, 700);
    pump(160);
    return clicked && m_bridge && m_bridge->popupOpen() == expectedPopup;
}

void Ui3SelfTest::closePopup() {
    if (m_bridge) m_bridge->closePopup();
    pump(160);
}

QString Ui3SelfTest::settingsPath() const {
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("settings.ini"));
}

QVariant Ui3SelfTest::settingsValue(const QString &key, const QVariant &def) const {
    QSettings s(settingsPath(), QSettings::IniFormat);
    return s.value(key, def);
}

bool Ui3SelfTest::settingsBool(const QString &key, bool def) const {
    return settingsValue(key, def).toBool();
}

QString Ui3SelfTest::settingsString(const QString &key, const QString &def) const {
    return settingsValue(key, def).toString();
}

qreal Ui3SelfTest::settingsDouble(const QString &key, qreal def) const {
    return settingsValue(key, def).toDouble();
}

QAction *Ui3SelfTest::trayAction(const QString &prefix) const {
    if (!m_w || !m_w->m_trayMenu) return nullptr;
    for (QAction *a : m_w->m_trayMenu->actions()) {
        if (a->isSeparator()) continue;
        if (a->text().startsWith(prefix)) return a;
    }
    return nullptr;
}

QStringList Ui3SelfTest::trayActionTexts() const {
    QStringList out;
    if (!m_w || !m_w->m_trayMenu) return out;
    for (QAction *a : m_w->m_trayMenu->actions()) {
        out << (a->isSeparator() ? QStringLiteral("---") : a->text());
    }
    return out;
}

Ui3SelfTest::ProcStats Ui3SelfTest::sampleStats() const {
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

bool Ui3SelfTest::capture(const QString &name) {
    if (!m_qt || !m_view || !m_overlay) return false;
    pump(120);
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) return false;
    const QRect sg = screen->geometry();
    QImage canvas(sg.size(), QImage::Format_ARGB32_Premultiplied);
    canvas.fill(QColor("#408FD0"));
    QPainter p(&canvas);

    if (m_overlay->isVisible()) {
        QImage ov(m_overlay->size(), QImage::Format_ARGB32_Premultiplied);
        ov.fill(Qt::transparent);
        m_overlay->render(&ov, QPoint(), QRegion(), QWidget::DrawChildren);
        const QPoint pos = m_overlay->mapToGlobal(QPoint(0, 0)) - sg.topLeft();
        p.drawImage(pos, ov);
    }
    if (m_qt->isVisible() && m_view->isVisible()) {
        QImage win(m_view->size(), QImage::Format_ARGB32_Premultiplied);
        win.fill(Qt::transparent);
        m_view->render(&win, QPoint(), QRegion(), QWidget::DrawChildren);
        const QPoint pos = m_qt->mapToGlobal(QPoint(0, 0)) - sg.topLeft();
        p.drawImage(pos, win);
    }
    for (QWidget *w : QApplication::topLevelWidgets()) {
        if (w == m_qt || !w->isVisible()) continue;
        if (w->width() == 20 && w->height() == 72) {
            QImage hi(w->size(), QImage::Format_ARGB32_Premultiplied);
            hi.fill(Qt::transparent);
            w->render(&hi, QPoint(), QRegion(), QWidget::DrawChildren);
            p.drawImage(w->mapToGlobal(QPoint(0, 0)) - sg.topLeft(), hi);
        }
    }
    p.end();
    m_lastCapture = canvas;
    m_lastCaptureScreenRect = sg;
    const QString path = QDir(m_out).filePath(name);
    const bool ok = canvas.save(path);
    if (!ok) qWarning().noquote() << "capture save failed:" << path;
    return ok;
}

QColor Ui3SelfTest::sampleLastCaptureAt(const QPointF &overlayLocal) const {
    if (m_lastCapture.isNull() || !m_overlay) return QColor();
    const QPoint screenPt = m_overlay->mapToGlobal(overlayLocal.toPoint());
    const QPoint imgPt = screenPt - m_lastCaptureScreenRect.topLeft();
    if (!m_lastCapture.rect().contains(imgPt)) return QColor();
    return m_lastCapture.pixelColor(imgPt);
}

void Ui3SelfTest::start() {
    if (m_running) return;
    m_running = true;
    QDir().mkpath(m_out);
    QFile::remove(QDir(m_out).filePath(QStringLiteral("ui3_selftest_report.txt")));
    writeLine(QStringLiteral("UI3 CANDIDATE SELFTEST (%1)").arg(m_resume ? QStringLiteral("resume")
                                                                        : QStringLiteral("main")));
    writeLine(QStringLiteral("EXE: %1").arg(QCoreApplication::applicationFilePath()));

    m_w->m_ui3BlockOsInput = true;
    m_overlay = m_w->m_overlay;
    for (QWidget *w : QApplication::topLevelWidgets()) {
        if (auto *qt = qobject_cast<QmlToolbar *>(w)) m_qt = qt;
    }
    if (!m_qt) {
        failAndQuit(QStringLiteral("未找到 QmlToolbar 顶级窗口"));
        return;
    }
    m_view = m_qt->findChild<QQuickWidget *>();
    m_bridge = m_qt->findChild<WgrBridge *>();
    m_root = m_view ? m_view->rootObject() : nullptr;
    if (!m_view || !m_bridge || !m_root || !m_overlay) {
        failAndQuit(QStringLiteral("候选关键对象缺失 view/bridge/root/overlay"));
        return;
    }
    rec(true, QStringLiteral("发现真实候选组件 QmlToolbar/Overlay/WgrBridge"));
    if (m_resume) runResumeFlow();
    else runMainFlow();
}

void Ui3SelfTest::runMainFlow() {
    if (!testStartup()) return;
    if (!testToolButtons()) return;
    if (!testDrawingUndoRedoClear()) return;
    if (!testColorPicker()) return;
    if (!testBrushPanel()) return;
    if (!testMenuAndTheme()) return;
    if (!testSettingsCenter()) return;
    if (!testTrayMenu()) return;
    if (!testSlideshow()) return;
    if (!testStressAndGeometry()) return;
    if (!testMajorUpdateDialog()) return;
    if (!testExitViaMenu()) return;
}

void Ui3SelfTest::runResumeFlow() {
    if (!testResumeChecks()) return;
}

bool Ui3SelfTest::testStartup() {
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen) { failAndQuit(QStringLiteral("无主屏幕")); return false; }
    const QRect sg = screen->geometry();
    const QRect ag = screen->availableGeometry();
    info(QStringLiteral("screen=%1x%2 available=%3x%4 dpr=%5 screens=%6")
             .arg(sg.width()).arg(sg.height()).arg(ag.width()).arg(ag.height())
             .arg(screen->devicePixelRatio()).arg(QGuiApplication::screens().size()));

    rec(m_w->m_toolbar && m_w->m_toolbar->isModern(),
        QStringLiteral("MainWindow 使用 modern 工具栏壳"));
    rec(m_qt->isCollapsed() && !m_qt->isVisible(),
        QStringLiteral("启动即贴边收起（工具栏隐藏）"),
        QStringLiteral("collapsed=%1 visible=%2").arg(m_qt->isCollapsed()).arg(m_qt->isVisible()));

    const QList<QWidget *> hs = visibleHandles();
    rec(hs.size() == 2, QStringLiteral("左右贴边箭头显示 2 个 20x72"),
        QStringLiteral("count=%1").arg(hs.size()));
    if (hs.size() == 2) {
        rec(hs[0]->x() == sg.left() && hs[1]->x() == sg.right() - 19
                && hs[0]->y() == sg.center().y() - 36 && hs[1]->y() == hs[0]->y(),
            QStringLiteral("贴边箭头位于左右屏幕边缘垂直居中"),
            QStringLiteral("L=(%1,%2) R=(%3,%4)")
                .arg(hs[0]->x()).arg(hs[0]->y()).arg(hs[1]->x()).arg(hs[1]->y()));
    }

    rec(m_overlay->isVisible(), QStringLiteral("批注层可见"));
    rec(m_overlay->tool() == Tool::Cursor && !m_overlay->isAnnotating(),
        QStringLiteral("初始为鼠标模式（非批注）"));
    rec(m_overlay->strokeCount() == 0, QStringLiteral("初始无笔迹"));

#ifdef Q_OS_WIN
    const HWND oh = reinterpret_cast<HWND>(m_overlay->winId());
    const LONG_PTR oex = GetWindowLongPtr(oh, GWL_EXSTYLE);
    rec((oex & WS_EX_TOPMOST) != 0, QStringLiteral("Overlay WS_EX_TOPMOST 已设置"));
    rec((oex & WS_EX_TRANSPARENT) != 0,
        QStringLiteral("鼠标模式 Overlay 设置 WS_EX_TRANSPARENT（点击穿透）"));
    rec((oex & WS_EX_LAYERED) != 0 && m_overlay->testAttribute(Qt::WA_TranslucentBackground),
        QStringLiteral("Overlay 透明分层窗口属性正确"));
#endif
    rec(m_w->m_tray && m_w->m_tray->isVisible(),
        QStringLiteral("托盘图标已调用 show()"),
        QStringLiteral("systemTrayAvailable=%1")
            .arg(QSystemTrayIcon::isSystemTrayAvailable() ? 1 : 0));
    QStringList texts = trayActionTexts();
    rec(texts.contains(QStringLiteral("设置")) && texts.contains(QStringLiteral("开机自启"))
            && texts.contains(QStringLiteral("重启 LumaInk"))
            && texts.contains(QStringLiteral("退出 LumaInk")),
        QStringLiteral("托盘菜单包含设置/开机自启/重启 LumaInk/退出 LumaInk"),
        texts.join(QStringLiteral(" | ")));

    capture(QStringLiteral("01_startup_collapsed.png"));
    rec(expandByHandle(), QStringLiteral("点击贴边箭头 → 工具栏展开"));
    rec(m_qt->isVisible() && !m_qt->isCollapsed(),
        QStringLiteral("展开后工具栏可见且非收起态"));
    rec(m_qt->width() == 640 && m_qt->height() == 76,
        QStringLiteral("普通工具栏几何 640x76"),
        QStringLiteral("%1x%2").arg(m_qt->width()).arg(m_qt->height()));
    const int anchor = ag.bottom() + 1 - 10;
    const int pillBottom = m_qt->y() + m_qt->height() - 10;
    rec(qAbs(pillBottom - anchor) <= 1,
        QStringLiteral("普通模式 pill 底缘锚定任务栏上方 10px"),
        QStringLiteral("pillBottom=%1 anchor=%2").arg(pillBottom).arg(anchor));
    rec(qAbs(m_qt->x() + m_qt->width() / 2 - sg.center().x()) <= 1,
        QStringLiteral("工具栏水平居中"));

#ifdef Q_OS_WIN
    const HWND th = reinterpret_cast<HWND>(m_qt->winId());
    const LONG_PTR tex = GetWindowLongPtr(th, GWL_EXSTYLE);
    const LONG_PTR tstyle = GetWindowLongPtr(th, GWL_STYLE);
    rec((tex & WS_EX_TOPMOST) && (tex & WS_EX_TOOLWINDOW) && (tex & WS_EX_LAYERED)
            && (tstyle & WS_POPUP) && !(tstyle & WS_CAPTION),
        QStringLiteral("工具栏窗口样式：TopMost/Tool/分层/无边框"),
        QStringLiteral("ex=0x%1 style=0x%2")
            .arg(static_cast<qulonglong>(tex), 0, 16)
            .arg(static_cast<qulonglong>(tstyle), 0, 16));
#endif
    rec(m_qt->testAttribute(Qt::WA_TranslucentBackground),
        QStringLiteral("工具栏启用 WA_TranslucentBackground"));
    capture(QStringLiteral("02_toolbar_expanded.png"));
    return true;
}

bool Ui3SelfTest::testToolButtons() {
    QQuickItem *undoBtn = findIconButton(QStringLiteral("undo"));
    QQuickItem *redoBtn = findIconButton(QStringLiteral("redo"));
    QQuickItem *clearBtn = findIconButton(QStringLiteral("clear"));
    rec(undoBtn && redoBtn && clearBtn, QStringLiteral("找到撤销/重做/清空按钮"));
    if (!undoBtn || !redoBtn || !clearBtn) return false;
    rec(!undoBtn->property("enabled").toBool() && !redoBtn->property("enabled").toBool(),
        QStringLiteral("初始撤销/重做按钮禁用（与引擎状态同步）"),
        QStringLiteral("undo=%1 redo=%2").arg(undoBtn->property("enabled").toBool())
            .arg(redoBtn->property("enabled").toBool()));

    // UI-5：左→右固定顺序：鼠标、圆笔、荧光笔、橡皮
    QQuickItem *orderCursor = findTip(QStringLiteral("鼠标"));
    QQuickItem *orderPen = findTip(QStringLiteral("画笔"));
    QQuickItem *orderHl = findTip(QStringLiteral("荧光笔"));
    QQuickItem *orderEraser = findTip(QStringLiteral("橡皮"));
    if (orderCursor && orderPen && orderHl && orderEraser) {
        const qreal xc = orderCursor->mapToScene(QPointF(0, 0)).x();
        const qreal xp = orderPen->mapToScene(QPointF(0, 0)).x();
        const qreal xh = orderHl->mapToScene(QPointF(0, 0)).x();
        const qreal xe = orderEraser->mapToScene(QPointF(0, 0)).x();
        rec(xc < xp && xp < xh && xh < xe,
            QStringLiteral("批注栏工具顺序为：鼠标、圆笔、荧光笔、橡皮"),
            QStringLiteral("x: 鼠标=%1 画笔=%2 荧光笔=%3 橡皮=%4")
                .arg(xc).arg(xp).arg(xh).arg(xe));
    } else {
        rec(false, QStringLiteral("未能找齐四个批注工具按钮（鼠标/画笔/荧光笔/橡皮）"));
    }

    struct Case { const char *tip; Tool tool; int qml; };
    const Case cases[] = {
        {"鼠标", Tool::Cursor, 2},
        {"画笔", Tool::Pen, 0},
        {"荧光笔", Tool::Highlighter, 1},
        {"橡皮", Tool::Eraser, 3},
    };
    for (const Case &c : cases) {
        QQuickItem *btn = findTip(QString::fromUtf8(c.tip));
        const bool clicked = clickQuickItem(btn);
        pump(120);
        const bool ok = clicked && m_overlay->tool() == c.tool
                        && m_bridge->qmlTool() == c.qml
                        && btn && btn->property("checked").toBool();
        QByteArray state;
        if (btn) {
            for (const Case &other : cases) {
                QQuickItem *ob = findTip(QString::fromUtf8(other.tip));
                if (ob) state += QByteArray(other.tip) + "=" + (ob->property("checked").toBool() ? "1" : "0") + " ";
            }
        }
        rec(ok, QStringLiteral("工具栏按钮 %1 → 引擎与 QML 状态同步").arg(QString::fromUtf8(c.tip)),
            QStringLiteral("tool=%1 qmlTool=%2 checked=%3")
                .arg(toolName(m_overlay->tool())).arg(m_bridge->qmlTool()).arg(state.constData()));
#ifdef Q_OS_WIN
        const LONG_PTR ex = GetWindowLongPtr(reinterpret_cast<HWND>(m_overlay->winId()), GWL_EXSTYLE);
        const bool passthrough = (ex & WS_EX_TRANSPARENT) != 0;
        rec(passthrough == (c.tool == Tool::Cursor),
            QStringLiteral("  切到%1后点击穿透样式与工具一致").arg(QString::fromUtf8(c.tip)),
            QStringLiteral("transparent=%1").arg(passthrough ? 1 : 0));
#endif
    }

    // 最终停在画笔，检查焦点与再同步
    clickQuickItem(findTip(QStringLiteral("画笔")));
    pump(160);
    rec(m_overlay->tool() == Tool::Pen && m_bridge->qmlTool() == 0,
        QStringLiteral("再次点击画笔 → Pen 生效"));
    rec(m_overlay->focusPolicy() == Qt::StrongFocus,
        QStringLiteral("切到批注工具后批注层具备键盘焦点接收能力（StrongFocus）"),
        QStringLiteral("focusPolicy=%1 focusWidget=%2")
            .arg(static_cast<int>(m_overlay->focusPolicy()))
            .arg(QApplication::focusWidget() ? QApplication::focusWidget()->metaObject()->className()
                                              : "null"));
    if (QApplication::focusWidget() != m_overlay) {
        info(QStringLiteral("隐藏隔离桌面不是当前输入桌面，系统不会激活前台窗口，"
                            "QApplication::focusWidget() 为 null；"
                            "“键盘焦点实际落在批注层”属 OS 前台层行为，自动化为未验证，"
                            "下方以进程内 QKeyEvent 验证 Overlay 键盘处理逻辑"));
    }
    return true;
}

bool Ui3SelfTest::testDrawingUndoRedoClear() {
    QScreen *screen = QGuiApplication::primaryScreen();
    const QRect sg = screen->geometry();
    auto pt = [&](qreal fx, qreal fy) {
        const QPoint gp(sg.left() + qRound(sg.width() * fx), sg.top() + qRound(sg.height() * fy));
        return QPointF(m_overlay->mapFromGlobal(gp));
    };
    const QVector<QPointF> pts = {pt(0.30, 0.34), pt(0.34, 0.38), pt(0.38, 0.39), pt(0.42, 0.36)};
    drawStroke(pts);
    rec(m_overlay->strokeCount() == 1, QStringLiteral("在真实 Overlay 上用画笔绘制 1 笔"),
        QStringLiteral("strokes=%1").arg(m_overlay->strokeCount()));
    if (m_overlay->strokeCount() != 1) return true;
    const Stroke s = m_overlay->m_strokes.last();
    rec(s.kind == Stroke::Pen && s.color.name() == QColor("#FF3B30").name()
            && qAbs(s.width - 4.0) < 0.01 && s.points.size() >= 4,
        QStringLiteral("落笔笔迹属性与默认画笔设置一致"),
        QStringLiteral("kind=%1 color=%2 width=%3 points=%4")
            .arg(s.kind == Stroke::Pen ? "Pen" : "Highlighter").arg(s.color.name())
            .arg(s.width).arg(s.points.size()));
    rec(m_overlay->canUndo() && !m_overlay->canRedo() && m_bridge->canUndo() && !m_bridge->canRedo(),
        QStringLiteral("落笔后 canUndo/canRedo 与工具栏同步"));
    QQuickItem *undoBtn = findIconButton(QStringLiteral("undo"));
    QQuickItem *redoBtn = findIconButton(QStringLiteral("redo"));
    rec(undoBtn && undoBtn->property("enabled").toBool() && redoBtn && !redoBtn->property("enabled").toBool(),
        QStringLiteral("落笔后撤销按钮启用、重做按钮保持禁用"));

    const bool capOk = capture(QStringLiteral("03_pen_stroke.png"));
    // 样条平滑会使折线控制点略偏离实际墨迹轨迹，在采样点邻域内查找红色抗锯齿像素
    QColor px;
    bool redFound = false;
    for (int dy = -18; dy <= 18 && !redFound; dy += 2) {
        for (int dx = -18; dx <= 18 && !redFound; dx += 2) {
            const QColor c = sampleLastCaptureAt(pts[1] + QPointF(dx, dy));
            if (c.isValid() && c.red() > 120 && c.red() > c.green() + 50
                && c.red() > c.blue() + 50) {
                px = c;
                redFound = true;
            }
        }
    }
    rec(capOk && redFound,
        QStringLiteral("截图采样笔迹位置呈现真实红色墨迹"),
        QStringLiteral("pixel=(%1,%2,%3)").arg(px.red()).arg(px.green()).arg(px.blue()));

    clickQuickItem(findIconButton(QStringLiteral("undo")));
    pump(160);
    rec(m_overlay->strokeCount() == 0 && !m_overlay->canUndo() && m_overlay->canRedo()
            && m_bridge->canRedo(),
        QStringLiteral("点击撤销 → 真实笔迹被撤销且重做可用"));
    undoBtn = findIconButton(QStringLiteral("undo"));
    redoBtn = findIconButton(QStringLiteral("redo"));
    rec(undoBtn && !undoBtn->property("enabled").toBool() && redoBtn && redoBtn->property("enabled").toBool(),
        QStringLiteral("撤销后按钮 enabled 状态同步"));

    clickQuickItem(findIconButton(QStringLiteral("redo")));
    pump(160);
    rec(m_overlay->strokeCount() == 1 && m_overlay->canUndo() && !m_overlay->canRedo(),
        QStringLiteral("点击重做 → 笔迹恢复且状态同步"),
        QStringLiteral("strokes=%1").arg(m_overlay->strokeCount()));

    clickQuickItem(findIconButton(QStringLiteral("clear")));
    pump(160);
    rec(m_overlay->strokeCount() == 0 && m_overlay->canUndo() && !m_overlay->canRedo(),
        QStringLiteral("点击清空 → 画布清空且清空动作可撤销"));
    clickQuickItem(findIconButton(QStringLiteral("undo")));
    pump(160);
    rec(m_overlay->strokeCount() == 1,
        QStringLiteral("撤销清空 → 原笔迹恢复"),
        QStringLiteral("strokes=%1").arg(m_overlay->strokeCount()));
    clickQuickItem(findIconButton(QStringLiteral("redo")));
    pump(160);
    rec(m_overlay->strokeCount() == 0,
        QStringLiteral("重做清空 → 再次清空"));
    clickQuickItem(findIconButton(QStringLiteral("undo")));
    pump(160);
    rec(m_overlay->strokeCount() == 1,
        QStringLiteral("再次撤销清空 → 保留 1 笔作为后续测试底稿"));

    // 进程内验证 Overlay 键盘快捷键处理（Ctrl+Z / Ctrl+Y），不依赖隐藏桌面的 OS 前台焦点
    {
        QKeyEvent kUndo(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
        QCoreApplication::sendEvent(m_overlay, &kUndo);
        pump(140);
        const bool undoByKey = m_overlay->strokeCount() == 0 && m_overlay->canRedo();
        QKeyEvent kRedo(QEvent::KeyPress, Qt::Key_Y, Qt::ControlModifier);
        QCoreApplication::sendEvent(m_overlay, &kRedo);
        pump(140);
        const bool redoByKey = m_overlay->strokeCount() == 1 && m_overlay->canUndo();
        rec(undoByKey && redoByKey,
            QStringLiteral("Overlay 键盘处理：Ctrl+Z 撤销 / Ctrl+Y 重做（进程内按键注入）"),
            QStringLiteral("undo=%1 redo=%2 strokes=%3")
                .arg(undoByKey).arg(redoByKey).arg(m_overlay->strokeCount()));
    }
    return true;
}

bool Ui3SelfTest::testColorPicker() {
    if (!openPopupByTip(QStringLiteral("批注颜色"), QStringLiteral("color"))) {
        rec(false, QStringLiteral("打开颜色选择器失败"));
        return true;
    }
    rec(m_qt->height() == 256, QStringLiteral("颜色选择器弹层窗口尺寸 640x256"),
        QStringLiteral("%1x%2").arg(m_qt->width()).arg(m_qt->height()));
    capture(QStringLiteral("05_color_popup.png"));

    QQuickItem *orange = findColorSwatch(QColor("#FF9F0A"), 36);
    const bool clickedOrange = clickQuickItem(orange);
    pump(160);
    const QList<QColor> recent1 = recentDotColors();
    rec(clickedOrange && m_overlay->color().name() == QStringLiteral("#ff9f0a")
            && m_bridge->currentColor().name() == QStringLiteral("#ff9f0a"),
        QStringLiteral("点击橙色色块 → Overlay/bridge 实际笔色变为 #FF9F0A"),
        QStringLiteral("overlay=%1 bridge=%2").arg(m_overlay->color().name(), m_bridge->currentColor().name()));
    rec(!recent1.isEmpty() && recent1.first().name() == QStringLiteral("#ff9f0a")
            && recent1.size() == 3,
        QStringLiteral("选中橙色后“最近使用”首位更新为橙色"),
        QStringLiteral("recent=%1").arg([&] {
            QStringList l; for (const QColor &c : recent1) l << c.name(); return l.join(',');
        }()));
    capture(QStringLiteral("06_color_orange_selected.png"));

    QQuickItem *green = findColorSwatch(QColor("#30D158"), 36);
    clickQuickItem(green);
    pump(160);
    QQuickItem *recentOrange = findColorSwatch(QColor("#FF9F0A"), 24);
    const bool clickedRecent = clickQuickItem(recentOrange);
    pump(160);
    const QList<QColor> recent2 = recentDotColors();
    rec(clickedRecent && m_overlay->color().name() == QStringLiteral("#ff9f0a")
            && !recent2.isEmpty() && recent2.first().name() == QStringLiteral("#ff9f0a"),
        QStringLiteral("点击最近使用的橙色圆点 → 实际笔色恢复并置顶最近颜色"),
        QStringLiteral("overlay=%1 recent0=%2")
            .arg(m_overlay->color().name(), recent2.isEmpty() ? QString() : recent2.first().name()));

    QScreen *screen = QGuiApplication::primaryScreen();
    const QRect sg = screen->geometry();
    auto pt = [&](qreal fx, qreal fy) {
        const QPoint gp(sg.left() + qRound(sg.width() * fx), sg.top() + qRound(sg.height() * fy));
        return QPointF(m_overlay->mapFromGlobal(gp));
    };
    drawStroke({pt(0.50, 0.34), pt(0.54, 0.38), pt(0.58, 0.39), pt(0.62, 0.36)});
    rec(m_overlay->strokeCount() == 2,
        QStringLiteral("选色后落笔产生第 2 条笔迹"),
        QStringLiteral("strokes=%1").arg(m_overlay->strokeCount()));
    if (!m_overlay->m_strokes.isEmpty()) {
        const Stroke s = m_overlay->m_strokes.last();
        rec(s.kind == Stroke::Pen && s.color.name() == QStringLiteral("#ff9f0a")
                && qAbs(s.width - 4.0) < 0.01,
            QStringLiteral("第 2 条笔迹真实颜色为橙色、宽度 4.0"),
            QStringLiteral("color=%1 width=%2").arg(s.color.name()).arg(s.width));
    }
    capture(QStringLiteral("07_color_pen_stroke.png"));
    return true;
}

bool Ui3SelfTest::testBrushPanel() {
    if (!openPopupByTip(QStringLiteral("笔刷设置"), QStringLiteral("brush"))) {
        rec(false, QStringLiteral("打开笔刷面板失败"));
        return true;
    }
    rec(m_qt->height() == 284, QStringLiteral("笔刷面板弹层窗口尺寸 640x284"),
        QStringLiteral("%1x%2").arg(m_qt->width()).arg(m_qt->height()));
    QQuickItem *slider = findSlider();
    rec(slider && qAbs(slider->property("value").toReal() - 4.0) < 0.05,
        QStringLiteral("笔刷面板打开时线宽显示当前值 4"),
        QStringLiteral("slider=%1").arg(slider ? slider->property("value").toReal() : -1.0));
    rec(findText(QStringLiteral("4.0 px")) != nullptr,
        QStringLiteral("线宽数值 pill 显示 4.0 px"));
    capture(QStringLiteral("08_brush_panel_initial.png"));

    if (!slider) return true;
    const qreal targetRatio = 0.75;
    clickQuickItemAt(slider, QPointF(9.0 + targetRatio * (slider->width() - 18.0),
                                     slider->height() / 2.0));
    pump(200);
    const qreal w1 = m_bridge->brushWidth();
    rec(w1 > 35.0 && w1 < 55.0 && qAbs(m_overlay->penWidth() - w1) < 0.06,
        QStringLiteral("拖动/点击线宽滑块 → 真实 Overlay 笔宽同步"),
        QStringLiteral("bridgeWidth=%1 overlayPenWidth=%2").arg(w1).arg(m_overlay->penWidth()));
    rec(findText(QString::number(w1, 'f', 1) + QStringLiteral(" px")) != nullptr,
        QStringLiteral("线宽数值 pill 与实际设置同步"),
        QStringLiteral("expected=%1 px").arg(QString::number(w1, 'f', 1)));
    capture(QStringLiteral("09_brush_width_pen.png"));

    QScreen *screen = QGuiApplication::primaryScreen();
    const QRect sg = screen->geometry();
    auto pt = [&](qreal fx, qreal fy) {
        const QPoint gp(sg.left() + qRound(sg.width() * fx), sg.top() + qRound(sg.height() * fy));
        return QPointF(m_overlay->mapFromGlobal(gp));
    };
    drawStroke({pt(0.30, 0.43), pt(0.34, 0.46), pt(0.38, 0.47), pt(0.42, 0.44)});
    rec(m_overlay->strokeCount() == 3,
        QStringLiteral("调整线宽后落笔产生第 3 条笔迹"),
        QStringLiteral("strokes=%1").arg(m_overlay->strokeCount()));
    if (!m_overlay->m_strokes.isEmpty()) {
        const Stroke s = m_overlay->m_strokes.last();
        rec(s.kind == Stroke::Pen && qAbs(s.width - w1) < 0.06
                && s.color.name() == QStringLiteral("#ff9f0a"),
            QStringLiteral("第 3 条画笔笔迹宽度与滑块/Overlay 完全一致"),
            QStringLiteral("strokeWidth=%1 overlayPenWidth=%2").arg(s.width).arg(m_overlay->penWidth()));
    }
    capture(QStringLiteral("10_brush_wide_stroke.png"));

    // 新行为（问题 2）：弹层打开时在批注层（工具栏窗口外）落笔/点击会同时关闭弹层，
    // 上一步落笔后笔刷面板已收起；这里重新展开再验证面板内的模式切换。
    auto reopenBrushPanel = [&]() {
        if (m_bridge->popupOpen() == QLatin1String("brush")) return true;
        const bool ok = openPopupByTip(QStringLiteral("笔刷设置"), QStringLiteral("brush"));
        waitUntil([this] { return m_qt->height() == 284 && m_qt->glassRegions().size() == 2; }, 900);
        pump(160);
        return ok && m_bridge->popupOpen() == QLatin1String("brush");
    };
    reopenBrushPanel();

    // 通过笔刷模式块切到荧光笔
    QQuickItem *hlMode = findText(QStringLiteral("荧光笔"));
    const bool clickedHl = clickQuickItem(hlMode);
    pump(200);
    QQuickItem *hlBtn = findTip(QStringLiteral("荧光笔"));
    rec(clickedHl && m_overlay->tool() == Tool::Highlighter && m_bridge->qmlTool() == 1
            && hlBtn && hlBtn->property("checked").toBool(),
        QStringLiteral("笔刷面板点击“荧光笔” → 引擎与工具栏同步切换到荧光笔"),
        QStringLiteral("tool=%1 qmlTool=%2").arg(toolName(m_overlay->tool())).arg(m_bridge->qmlTool()));
    capture(QStringLiteral("11_brush_highlighter_mode.png"));

    // 重新读取滑块（模式切换不重建面板，但保持查找方式一致）
    slider = findSlider();
    if (slider) {
        clickQuickItemAt(slider, QPointF(9.0 + 0.50 * (slider->width() - 18.0),
                                         slider->height() / 2.0));
        pump(200);
    }
    const qreal w2 = m_bridge->brushWidth();
    const qreal expectedHl = qBound(14.0, w2 * 1.6, 60.0);
    rec(qAbs(m_overlay->penWidth() - w2) < 0.06 && w2 > 25.0,
        QStringLiteral("荧光笔模式下调整线宽滑块仍写入真实笔宽参数"),
        QStringLiteral("sliderWidth=%1 overlayPenWidth=%2").arg(w2).arg(m_overlay->penWidth()));
    rec(findText(QString::number(w2, 'f', 1) + QStringLiteral(" px")) != nullptr,
        QStringLiteral("荧光笔模式数值 pill 同步"));

    drawStroke({pt(0.50, 0.43), pt(0.53, 0.455), pt(0.56, 0.46),
                pt(0.59, 0.46), pt(0.62, 0.44)});
    rec(m_overlay->strokeCount() == 4,
        QStringLiteral("荧光笔落笔产生第 4 条笔迹"),
        QStringLiteral("strokes=%1").arg(m_overlay->strokeCount()));
    if (!m_overlay->m_strokes.isEmpty()) {
        const Stroke s = m_overlay->m_strokes.last();
        rec(s.kind == Stroke::Highlighter && qAbs(s.width - expectedHl) < 0.06
                && s.color.name() == QStringLiteral("#ff9f0a"),
            QStringLiteral("第 4 条荧光笔真实宽度与预览公式/Overlay 一致"),
            QStringLiteral("strokeWidth=%1 expected=%2 (slider=%3)")
                .arg(s.width).arg(expectedHl).arg(w2));
    }
    capture(QStringLiteral("12_highlighter_stroke.png"));

    // 荧光笔落笔同样已关闭笔刷面板：重新展开后再切回画笔模式
    reopenBrushPanel();

    // 切回画笔模式并关闭弹层
    QQuickItem *penMode = findText(QStringLiteral("画笔"));
    const bool clickedPen = clickQuickItem(penMode);
    pump(180);
    QQuickItem *penBtn = findTip(QStringLiteral("画笔"));
    rec(clickedPen && m_overlay->tool() == Tool::Pen && m_bridge->qmlTool() == 0
            && penBtn && penBtn->property("checked").toBool(),
        QStringLiteral("笔刷面板点击“画笔” → 切回 Pen 并同步工具栏"),
        QStringLiteral("tool=%1 checked=%2").arg(toolName(m_overlay->tool()))
            .arg(penBtn ? penBtn->property("checked").toBool() : false));

    // 笔刷与撤销/重做栈仍联动
    clickQuickItem(findIconButton(QStringLiteral("undo")));
    pump(160);
    const bool undone = m_overlay->strokeCount() == 3;
    clickQuickItem(findIconButton(QStringLiteral("redo")));
    pump(160);
    rec(undone && m_overlay->strokeCount() == 4,
        QStringLiteral("荧光笔笔迹可正常撤销/重做（与既有引擎栈兼容）"),
        QStringLiteral("strokes=%1").arg(m_overlay->strokeCount()));

    closePopup();
    m_expectedColor = m_overlay->color();
    m_expectedWidth = m_overlay->penWidth();
    m_expectedLastTool = static_cast<int>(Tool::Pen);
    info(QStringLiteral("brush expected: color=%1 width=%2")
             .arg(m_expectedColor.name()).arg(m_expectedWidth));
    return true;
}

bool Ui3SelfTest::testMenuAndTheme() {
    if (!openPopupByTip(QStringLiteral("更多功能"), QStringLiteral("menu"))) {
        rec(false, QStringLiteral("打开主菜单失败"));
        return true;
    }
    rec(m_qt->height() == 240 && m_qt->width() == 640,
        QStringLiteral("主菜单弹层窗口尺寸 640x240（3 项菜单）"),
        QStringLiteral("%1x%2").arg(m_qt->width()).arg(m_qt->height()));
    QQuickItem *menuRoot = findItem([](QQuickItem *it) {
        return it->objectName() == QStringLiteral("wgrMainMenu");
    });
    rec(menuRoot && menuRoot->property("entryCount").toInt() == 3
            && findText(QStringLiteral("开机自启")) && findText(QStringLiteral("设置"))
            && findText(QStringLiteral("切换主题"))
            && !findAllItems([](QQuickItem *it) {
                   const QString t = it->property("text").toString();
                   return t == QStringLiteral("退出 LumaInk") || t == QStringLiteral("退出放映");
               }).size(),
        QStringLiteral("“...”主菜单仅含开机自启/设置/切换主题，不含退出 LumaInk/退出放映"),
        QStringLiteral("entryCount=%1")
            .arg(menuRoot ? menuRoot->property("entryCount").toInt() : -1));
    capture(QStringLiteral("13_menu_dark.png"));

    QAction *actAuto = trayAction(QStringLiteral("开机自启"));
    rec(m_bridge->autostart() == false && actAuto && actAuto->isChecked() == false
            && settingsBool(QStringLiteral("ui/autostart"), true) == false,
        QStringLiteral("初始自启状态三处一致：settings=false / bridge=false / 托盘未勾选"),
        QStringLiteral("settings=%1 bridge=%2 tray=%3")
            .arg(settingsBool(QStringLiteral("ui/autostart"), true))
            .arg(m_bridge->autostart()).arg(actAuto ? actAuto->isChecked() : -1));

    // 菜单切换开机自启（manageAutostart=false，只写本地 settings，不改注册表）
    clickQuickItem(findText(QStringLiteral("开机自启")));
    pump(180);
    rec(settingsBool(QStringLiteral("ui/autostart"), false) == true && m_bridge->autostart()
            && actAuto && actAuto->isChecked(),
        QStringLiteral("主菜单切换开机自启 ON → 写入 settings 并同步 QML 与托盘勾选"),
        QStringLiteral("settings=%1 bridge=%2 tray=%3")
            .arg(settingsBool(QStringLiteral("ui/autostart"), false)).arg(m_bridge->autostart())
            .arg(actAuto ? actAuto->isChecked() : -1));
    clickQuickItem(findText(QStringLiteral("开机自启")));
    pump(180);
    rec(settingsBool(QStringLiteral("ui/autostart"), true) == false && !m_bridge->autostart()
            && actAuto && !actAuto->isChecked(),
        QStringLiteral("主菜单再次切换开机自启 OFF → 三处同步关闭"));
    clickQuickItem(findText(QStringLiteral("开机自启")));
    pump(180);
    rec(settingsBool(QStringLiteral("ui/autostart"), false) == true && m_bridge->autostart()
            && actAuto && actAuto->isChecked(),
        QStringLiteral("主菜单切回开机自启 ON（后续持久化测试保留为 true）"));
    m_expectedAutostart = true;

    // 主题切换：内存 QML + bridge + settings.ini 即时持久化
    const QColor darkTint = mainGlassTint();
    rec(m_bridge->darkMode() && darkTint.red() < 100,
        QStringLiteral("初始为深色主题且玻璃材质为深色"),
        QStringLiteral("darkMode=%1 tint=(%2,%3,%4)")
            .arg(m_bridge->darkMode()).arg(darkTint.red()).arg(darkTint.green()).arg(darkTint.blue()));
    clickQuickItem(findText(QStringLiteral("切换主题")));
    pump(260);
    const QColor lightTint = mainGlassTint();
    rec(!m_bridge->darkMode() && lightTint.red() > 200
            && settingsString(QStringLiteral("ui/theme")) == QStringLiteral("light")
            && !m_bridge->followSystemTheme()
            && !settingsBool(QStringLiteral("ui/followSystemTheme"), true),
        QStringLiteral("主菜单切换主题 → 浅色生效/落盘 ui/theme=light，并关闭跟随系统"),
        QStringLiteral("darkMode=%1 tint.r=%2 settings=%3 follow=%4")
            .arg(m_bridge->darkMode()).arg(lightTint.red())
            .arg(settingsString(QStringLiteral("ui/theme")))
            .arg(m_bridge->followSystemTheme()));
    capture(QStringLiteral("14_menu_light.png"));
    clickQuickItem(findText(QStringLiteral("切换主题")));
    pump(260);
    rec(m_bridge->darkMode() && mainGlassTint().red() < 100
            && settingsString(QStringLiteral("ui/theme")) == QStringLiteral("dark"),
        QStringLiteral("再次切换主题 → 恢复深色并持久化 ui/theme=dark"),
        QStringLiteral("darkMode=%1 settings=%2")
            .arg(m_bridge->darkMode()).arg(settingsString(QStringLiteral("ui/theme"))));

    // 从主菜单进入设置中心
    const bool clickedSettings = clickQuickItem(findText(QStringLiteral("设置")));
    waitUntil([this] { return m_bridge->popupOpen() == QStringLiteral("settings"); }, 800);
    pump(220);
    rec(clickedSettings && m_bridge->popupOpen() == QStringLiteral("settings"),
        QStringLiteral("主菜单点击“设置” → 打开设置中心"));
    return true;
}

bool Ui3SelfTest::testSettingsCenter() {
    if (m_bridge->popupOpen() != QStringLiteral("settings")) {
        rec(false, QStringLiteral("设置中心未处于打开状态"));
        return true;
    }
    rec(m_qt->width() == 656 && m_qt->height() == 508,
        QStringLiteral("设置中心弹层窗口尺寸 656x508"),
        QStringLiteral("%1x%2").arg(m_qt->width()).arg(m_qt->height()));
    rec(findText(QStringLiteral("通用")) && findText(QStringLiteral("外观"))
            && findText(QStringLiteral("手势")) && findText(QStringLiteral("关于")),
        QStringLiteral("设置中心四个导航项可见"));
    rec(findText(QStringLiteral("基础行为")) && findText(QStringLiteral("窗口行为"))
            && !findText(QStringLiteral("主题外观")),
        QStringLiteral("通用页卡片为“基础行为 / 窗口行为”（主题外观归入外观页）"));
    capture(QStringLiteral("15_settings_general_dark.png"));

    QList<QQuickItem *> sw = findSwitches();
    rec(sw.size() == 1, QStringLiteral("通用页仅有 1 个真实开关（开机自启）"),
        QStringLiteral("count=%1").arg(sw.size()));
    if (sw.size() == 1) {
        const QPointF p0 = sw[0]->mapToScene(QPointF(sw[0]->width() / 2, sw[0]->height() / 2));
        QQuickItem *autoTitle = findText(QStringLiteral("开机自启"));
        const qreal yAuto = autoTitle ? autoTitle->mapToScene(QPointF(0, autoTitle->height() / 2)).y() : -999;
        rec(qAbs(p0.y() - yAuto) < 18,
            QStringLiteral("通用页开关对应“开机自启”行"),
            QStringLiteral("sw0.y=%1 auto.y=%2").arg(p0.y()).arg(yAuto));
        rec(sw[0]->property("checked").toBool() == m_bridge->autostart(),
            QStringLiteral("通用页开关勾选状态反映真实后端起停状态"),
            QStringLiteral("autostart=%1 switch=%2")
                .arg(m_bridge->autostart()).arg(sw[0]->property("checked").toBool()));
    }
    rec(countVisibleText(QStringLiteral("说明")) == 4,
        QStringLiteral("通用页 4 条非开关行标注“说明”（放映联动/退出方式/置顶/贴边）"),
        QStringLiteral("count=%1").arg(countVisibleText(QStringLiteral("说明"))));

    // 外观页：跟随系统 + 深浅主题 + 玻璃效果（设计规范模块已删除）
    clickQuickItem(findText(QStringLiteral("外观")));
    pump(220);
    rec(findText(QStringLiteral("主题外观")) && findText(QStringLiteral("玻璃效果"))
            && !findText(QStringLiteral("设计规范")) && !findText(QStringLiteral("设计概览")),
        QStringLiteral("切换“外观”页 → 主题外观/玻璃效果显示，无设计规范/设计概览模块"));
    auto findNamed = [this](const QString &name) {
        return findItem([&](QQuickItem *it) { return it->objectName() == name; });
    };
    QQuickItem *swFollow = findNamed(QStringLiteral("switchFollowSystemTheme"));
    QQuickItem *swTheme = findNamed(QStringLiteral("switchTheme"));
    rec(swFollow && swTheme && findSwitches().size() == 2
            && swFollow->property("checked").toBool() == m_bridge->followSystemTheme()
            && !swFollow->property("checked").toBool()
            && swTheme->property("checked").toBool() == m_bridge->darkMode(),
        QStringLiteral("外观页 2 个真实开关：跟随系统与深浅主题状态均与后端一致"),
        QStringLiteral("switches=%1 followChecked=%2 themeChecked=%3 follow=%4 darkMode=%5")
            .arg(findSwitches().size())
            .arg(swFollow ? swFollow->property("checked").toBool() : -1)
            .arg(swTheme ? swTheme->property("checked").toBool() : -1)
            .arg(m_bridge->followSystemTheme()).arg(m_bridge->darkMode()));
    rec(countVisibleText(QStringLiteral("说明")) == 1,
        QStringLiteral("外观页仅保留 1 条“说明”（玻璃效果），设计规范 3 条已删除"),
        QStringLiteral("count=%1").arg(countVisibleText(QStringLiteral("说明"))));
    rec(findText(QStringLiteral("自包含半透明玻璃材质，未启用系统实时背景模糊"), false) != nullptr,
        QStringLiteral("外观页如实描述玻璃材质（不宣称未启用的实时背景模糊）"));
    rec(!findText(QStringLiteral("品牌强调色")) && !findText(QStringLiteral("图标描边"))
            && !findText(QStringLiteral("圆角体系")) && !findText(QStringLiteral("未实现")),
        QStringLiteral("外观页设计规范行已删除，跟随系统不再标注未实现"));
    capture(QStringLiteral("16_settings_look_dark.png"));

    // 在外观页操作真实主题开关：深 -> 浅 -> 深，验证跟随系统已关闭且即时持久化
    if (swTheme) {
        clickQuickItem(swTheme);
        pump(260);
        const QColor tint = mainGlassTint();
        swTheme = findNamed(QStringLiteral("switchTheme"));
        swFollow = findNamed(QStringLiteral("switchFollowSystemTheme"));
        rec(!m_bridge->darkMode() && tint.red() > 200
                && settingsString(QStringLiteral("ui/theme")) == QStringLiteral("light")
                && !m_bridge->followSystemTheme()
                && swTheme && !swTheme->property("checked").toBool()
                && swFollow && !swFollow->property("checked").toBool(),
            QStringLiteral("设置中心切换深浅主题开关 → 浅色即时生效并保存 settings"),
            QStringLiteral("darkMode=%1 tint.r=%2 settings=%3")
                .arg(m_bridge->darkMode()).arg(tint.red()).arg(settingsString(QStringLiteral("ui/theme"))));
        capture(QStringLiteral("19_settings_look_light.png"));
        swTheme = findNamed(QStringLiteral("switchTheme"));
        if (swTheme) clickQuickItem(swTheme);
        pump(240);
        rec(m_bridge->darkMode() && settingsString(QStringLiteral("ui/theme")) == QStringLiteral("dark"),
            QStringLiteral("设置中心再次切换主题开关 → 恢复深色并保存"));
    }

    // 手势页
    clickQuickItem(findText(QStringLiteral("手势")));
    pump(200);
    rec(findText(QStringLiteral("触控书写")) && findText(QStringLiteral("防误触"))
            && findText(QStringLiteral("多指手势")) && findText(QStringLiteral("边缘保护")),
        QStringLiteral("切换“手势”页 → 触控书写/防误触卡片与内容显示"));
    rec(findSwitches().isEmpty() && countVisibleText(QStringLiteral("说明")) == 4,
        QStringLiteral("手势页无真实开关，4 行均为只读“说明”"),
        QStringLiteral("switches=%1 notes=%2")
            .arg(findSwitches().size()).arg(countVisibleText(QStringLiteral("说明"))));
    capture(QStringLiteral("17_settings_gesture.png"));

    // 关于页
    clickQuickItem(findText(QStringLiteral("关于")));
    pump(200);
    rec(findText(QStringLiteral("版本信息")) && findText(QStringLiteral("开源许可"))
            && findText(QStringLiteral("LumaInk v1.3"))
            && !findText(QStringLiteral("UI-5 发行版"))
            && !findText(QStringLiteral("构建类型")),
        QStringLiteral("切换“关于”页 → 版本信息仅显示 LumaInk v1.3，旧构建类型已删除"));
    rec(findSwitches().size() == 1 && findText(QStringLiteral("自动检查更新"))
            && countVisibleText(QStringLiteral("说明")) == 3,
        QStringLiteral("关于页保留“自动检查更新”真实开关与 3 个只读“说明”徽标"),
        QStringLiteral("switches=%1 notes=%2")
            .arg(findSwitches().size()).arg(countVisibleText(QStringLiteral("说明"))));
    capture(QStringLiteral("18_settings_about.png"));

    // 回到通用页，操作真实开机自启开关
    clickQuickItem(findText(QStringLiteral("通用")));
    pump(220);
    sw = findSwitches();
    if (sw.size() == 1) {
        QAction *actAuto = trayAction(QStringLiteral("开机自启"));
        clickQuickItem(sw[0]);
        pump(220);
        rec(settingsBool(QStringLiteral("ui/autostart"), true) == false && !m_bridge->autostart()
                && actAuto && !actAuto->isChecked(),
            QStringLiteral("设置中心关闭开机自启 → settings/bridge/托盘勾选同步为 false"),
            QStringLiteral("settings=%1 bridge=%2 tray=%3")
                .arg(settingsBool(QStringLiteral("ui/autostart"), true))
                .arg(m_bridge->autostart()).arg(actAuto ? actAuto->isChecked() : -1));
        sw = findSwitches();
        if (sw.size() == 1) clickQuickItem(sw[0]);
        pump(220);
        rec(settingsBool(QStringLiteral("ui/autostart"), false) == true && m_bridge->autostart()
                && actAuto && actAuto->isChecked(),
            QStringLiteral("设置中心重新开启开机自启 → 三处同步为 true"));
    } else {
        rec(false, QStringLiteral("通用页未找到开机自启真实开关"),
            QStringLiteral("switches=%1").arg(sw.size()));
    }
    closePopup();
    return true;
}

bool Ui3SelfTest::testTrayMenu() {
    QAction *actToggle = trayAction(QStringLiteral("开始 / 停止批注"));
    QAction *actBar = trayAction(QStringLiteral("收起 / 展开工具栏"));
    QAction *actSettings = trayAction(QStringLiteral("设置"));
    QAction *actAuto = trayAction(QStringLiteral("开机自启"));
    QAction *actEula = trayAction(QStringLiteral("查看使用须知"));
    QAction *actRestart = trayAction(QStringLiteral("重启 LumaInk"));
    QAction *actQuit = trayAction(QStringLiteral("退出 LumaInk"));
    rec(actToggle && actBar && actSettings && actAuto && actEula && actRestart && actQuit,
        QStringLiteral("托盘菜单七项动作齐全（含重启 LumaInk）"),
        trayActionTexts().join(QStringLiteral(" | ")));
    if (!actToggle || !actBar || !actSettings || !actAuto || !actRestart || !actQuit) return false;

    // 开始/停止批注真实切换工具与点击穿透
    rec(m_overlay->tool() == Tool::Pen, QStringLiteral("托盘切换测试前当前工具为 Pen"));
    actToggle->trigger();
    pump(200);
#ifdef Q_OS_WIN
    bool passthrough = (GetWindowLongPtr(reinterpret_cast<HWND>(m_overlay->winId()), GWL_EXSTYLE)
                        & WS_EX_TRANSPARENT) != 0;
#else
    bool passthrough = true;
#endif
    rec(m_overlay->tool() == Tool::Cursor && passthrough && m_bridge->qmlTool() == 2,
        QStringLiteral("托盘“开始/停止批注” → 切到鼠标模式并恢复点击穿透"),
        QStringLiteral("tool=%1 transparent=%2").arg(toolName(m_overlay->tool())).arg(passthrough));
    actToggle->trigger();
    pump(200);
    rec(m_overlay->tool() == Tool::Pen && m_bridge->qmlTool() == 0,
        QStringLiteral("再次触发托盘开始/停止批注 → 恢复上次绘制工具 Pen（记住画笔）"),
        QStringLiteral("tool=%1").arg(toolName(m_overlay->tool())));

    // 收起/展开
    actBar->trigger();
    pump(450);
    rec(m_qt->isCollapsed() && !m_qt->isVisible() && visibleHandles().size() == 2,
        QStringLiteral("托盘“收起/展开工具栏” → 收起并显示两侧箭头"));
    actBar->trigger();
    pump(520);
    rec(m_qt->isVisible() && !m_qt->isCollapsed(),
        QStringLiteral("再次触发托盘收起/展开 → 工具栏展开"));

    // 托盘“设置”从收起态自动展开并打开设置中心
    rec(collapseByToolbarButton(), QStringLiteral("准备收起态以验证托盘设置入口"));
    actSettings->trigger();
    waitUntil([this] { return m_bridge->popupOpen() == QStringLiteral("settings"); }, 900);
    pump(280);
    rec(m_qt->isVisible() && !m_qt->isCollapsed()
            && m_bridge->popupOpen() == QStringLiteral("settings"),
        QStringLiteral("托盘“设置”从收起态自动展开并打开设置中心"),
        QStringLiteral("visible=%1 collapsed=%2 popup=%3")
            .arg(m_qt->isVisible()).arg(m_qt->isCollapsed()).arg(m_bridge->popupOpen()));
    closePopup();

    // 托盘“开机自启”与 QML/设置双向同步
    rec(actAuto->isCheckable() && actAuto->isChecked()
            && settingsBool(QStringLiteral("ui/autostart"), false) && m_bridge->autostart(),
        QStringLiteral("托盘自启初始 checked=true 与 settings/bridge 一致"));
    actAuto->trigger();
    pump(220);
    rec(!actAuto->isChecked() && !settingsBool(QStringLiteral("ui/autostart"), true)
            && !m_bridge->autostart(),
        QStringLiteral("托盘取消开机自启 → settings 与 QML 开关同步关闭"),
        QStringLiteral("tray=%1 settings=%2 bridge=%3")
            .arg(actAuto->isChecked()).arg(settingsBool(QStringLiteral("ui/autostart"), true))
            .arg(m_bridge->autostart()));
    actAuto->trigger();
    pump(220);
    rec(actAuto->isChecked() && settingsBool(QStringLiteral("ui/autostart"), false)
            && m_bridge->autostart(),
        QStringLiteral("托盘重新勾选开机自启 → 三处同步开启"));
    info(QStringLiteral("tray actual notification-area click is OS-shell level; verified menu actions only"));
    return true;
}

bool Ui3SelfTest::testSlideshow() {
    // 从收起态进入放映，验证与 classic 对齐的自动展开/贴底
    if (!collapseByToolbarButton()) {
        rec(false, QStringLiteral("放映测试前收起工具栏失败"));
        return true;
    }
    const QRect sg = QGuiApplication::primaryScreen()->geometry();
    DummySlideshowWindow *dummy = new DummySlideshowWindow;
    dummy->show();
    pump(180);
    const bool detected = waitUntil([this] { return m_w->m_slideshow; }, 3000, 80);
    pump(300);
    rec(detected && m_bridge->slideshow(),
        QStringLiteral("模拟 PowerPoint 放映窗口（WGR_DEBUG 钩子）→ 自动进入放映模式"),
        QStringLiteral("detected=%1 bridge.slideshow=%2").arg(detected).arg(m_bridge->slideshow()));
    rec(m_qt->isVisible() && !m_qt->isCollapsed(),
        QStringLiteral("收起态进入放映 → 工具栏自动展开（classic 对齐修复）"),
        QStringLiteral("visible=%1 collapsed=%2")
            .arg(m_qt->isVisible()).arg(m_qt->isCollapsed()));
    const QRect wg = m_qt->geometry();
    rec(wg.width() == 640 && wg.height() == 66,
        QStringLiteral("放映模式窗口尺寸 640x66（裁剪底部透明阴影留白，不再为上方页码 chip 预留空间）"),
        QStringLiteral("%1x%2").arg(wg.width()).arg(wg.height()));
    rec(wg.y() + wg.height() == sg.bottom() + 1 && wg.bottom() <= sg.bottom(),
        QStringLiteral("放映模式 pill 底缘贴屏幕最下沿且整个窗口底边不越出屏幕（GPU 采样矩形合法）"),
        QStringLiteral("windowBottom=%1 screenBottom+1=%2 pillBottom=%3")
            .arg(wg.y() + wg.height()).arg(sg.bottom() + 1).arg(wg.y() + wg.height()));
    rec(m_overlay->strokeCount() == 0 && m_overlay->tool() == Tool::Pen,
        QStringLiteral("进入放映重置墨迹且保留当前画笔工具"),
        QStringLiteral("strokes=%1 tool=%2").arg(m_overlay->strokeCount()).arg(toolName(m_overlay->tool())));

    QWidget *pagerL = m_qt->leftSlidePager();
    QWidget *pagerR = m_qt->rightSlidePager();
    const int pagerY = sg.center().y() - 84;
    rec(pagerL && pagerR && pagerL->isVisible() && pagerR->isVisible(),
        QStringLiteral("放映模式在屏幕左右两侧显示伪玻璃翻页条"));
    rec(pagerL && pagerR && pagerL->size().width() == 54 && pagerL->size().height() == 168
            && pagerR->size().width() == 54 && pagerR->size().height() == 168
            && pagerL->x() == sg.left() + 2 && pagerR->x() == sg.right() - 53
            && qAbs(pagerL->y() - pagerY) <= 1 && qAbs(pagerR->y() - pagerY) <= 1,
        QStringLiteral("两侧翻页条 54x168 贴屏幕左右边缘垂直居中"),
        QStringLiteral("L=%1,%2 R=%3,%4 expectY=%5 screen=%6,%7..%8,%9")
            .arg(pagerL ? pagerL->x() : -1).arg(pagerL ? pagerL->y() : -1)
            .arg(pagerR ? pagerR->x() : -1).arg(pagerR ? pagerR->y() : -1)
            .arg(pagerY).arg(sg.left()).arg(sg.top()).arg(sg.right()).arg(sg.bottom()));
    QQuickWidget *pagerViewL = pagerL ? pagerL->findChild<QQuickWidget *>() : nullptr;
    QQuickWidget *pagerViewR = pagerR ? pagerR->findChild<QQuickWidget *>() : nullptr;
    QQuickItem *pagerRootL = pagerViewL ? pagerViewL->rootObject() : nullptr;
    QQuickItem *pagerRootR = pagerViewR ? pagerViewR->rootObject() : nullptr;
    rec(pagerRootL && pagerRootR
            && pagerRootL->objectName() == QStringLiteral("wgrSlidePager")
            && pagerRootR->objectName() == QStringLiteral("wgrSlidePager")
            && pagerRootL->property("liquidGlass").toBool()
            && pagerRootR->property("liquidGlass").toBool()
            && pagerRootL->property("darkMode").toBool() == m_bridge->darkMode()
            && pagerRootR->property("darkMode").toBool() == m_bridge->darkMode(),
        QStringLiteral("两侧翻页条复用批注栏同款 Liquid Glass WgrGlassPanel（含主题同步）"),
        QStringLiteral("L=%1 dark=%2 R=%3 dark=%4 bridgeDark=%5")
            .arg(pagerRootL ? pagerRootL->objectName() : QString())
            .arg(pagerRootL ? pagerRootL->property("darkMode").toBool() : false)
            .arg(pagerRootR ? pagerRootR->objectName() : QString())
            .arg(pagerRootR ? pagerRootR->property("darkMode").toBool() : false)
            .arg(m_bridge->darkMode()));

    rec(!findText(QStringLiteral("◀")) && !findText(QStringLiteral("▶")),
        QStringLiteral("旧版批注栏上方页码翻页 chip 已移除（不重复显示翻页键）"));

    auto pagerTextIs = [this](const QString &t) {
        QWidget *l = m_qt->leftSlidePager();
        QWidget *r = m_qt->rightSlidePager();
        return l && r && l->isVisible() && r->isVisible()
               && l->property("pageText").toString() == t
               && r->property("pageText").toString() == t;
    };
    const bool infoOk = waitUntil([this, pagerTextIs] {
        return m_bridge->pageCurrent() == 2 && m_bridge->pageTotal() == 5
               && pagerTextIs(QStringLiteral("2/5"));
    }, 3000, 80);
    const bool qmlPagerTextOk = pagerRootL && pagerRootR
                                && pagerRootL->property("pageText").toString() == QStringLiteral("2/5")
                                && pagerRootR->property("pageText").toString() == QStringLiteral("2/5");
    rec(infoOk && qmlPagerTextOk && m_overlay->m_slideIndex == 2,
        QStringLiteral("模拟页码 2/5 → 两侧翻页条（含 QML 玻璃层）中间显示 2/5 且 Overlay 当前页索引同步"),
        QStringLiteral("page=%1/%2 left=%3 right=%4 slideIndex=%5")
            .arg(m_bridge->pageCurrent()).arg(m_bridge->pageTotal())
            .arg(pagerL ? pagerL->property("pageText").toString() : QString())
            .arg(pagerR ? pagerR->property("pageText").toString() : QString())
            .arg(m_overlay->m_slideIndex));
    // 放映模式下的“...”菜单必须与普通模式一致：仅 3 项，不重复提供退出放映/退出 LumaInk
    const bool slideMenuOpened =
        openPopupByTip(QStringLiteral("更多功能"), QStringLiteral("menu"));
    QQuickItem *slideMenuRoot = findItem([](QQuickItem *it) {
        return it->objectName() == QStringLiteral("wgrMainMenu");
    });
    QList<QQuickItem *> visibleTexts = findAllItems([](QQuickItem *it) {
        return it->property("text").isValid() && !it->property("text").toString().isEmpty();
    }, true);
    int exitSlideshowTextCount = 0;
    int exitWgrTextCount = 0;
    for (QQuickItem *it : visibleTexts) {
        const QString t = it->property("text").toString();
        if (t == QStringLiteral("退出放映")) ++exitSlideshowTextCount;
        if (t == QStringLiteral("退出 LumaInk")) ++exitWgrTextCount;
    }
    rec(slideMenuOpened && slideMenuRoot && slideMenuRoot->property("entryCount").toInt() == 3
            && exitSlideshowTextCount == 1 && exitWgrTextCount == 0,
        QStringLiteral("放映模式“...”菜单与普通模式一致（3 项，无重复退出放映/退出 LumaInk）"),
        QStringLiteral("opened=%1 entryCount=%2 exitSlideshowTexts=%3 exitWgrTexts=%4")
            .arg(slideMenuOpened)
            .arg(slideMenuRoot ? slideMenuRoot->property("entryCount").toInt() : -1)
            .arg(exitSlideshowTextCount).arg(exitWgrTextCount));
    closePopup();
    pump(150);

    rec(findText(QStringLiteral("退出放映")),
        QStringLiteral("放映条保留底部“退出放映”专用按钮，左右翻页条提供上一页/下一页与页码"));
    capture(QStringLiteral("20_slideshow_page2.png"));

    // 按页墨迹桶：第 2 页落笔 → 切到第 3 页清空 → 切回第 2 页恢复
    auto pt = [&](qreal fx, qreal fy) {
        const QPoint gp(sg.left() + qRound(sg.width() * fx), sg.top() + qRound(sg.height() * fy));
        return QPointF(m_overlay->mapFromGlobal(gp));
    };
    drawStroke({pt(0.32, 0.62), pt(0.37, 0.66), pt(0.42, 0.64)});
    const int page2Strokes = m_overlay->strokeCount();
    QFile sf(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("WGR_TEST_SLIDE")));
    bool wrote3 = false;
    if (sf.open(QIODevice::WriteOnly | QIODevice::Text)) {
        sf.write("3/5\n");
        sf.close();
        wrote3 = true;
    }
    const bool toPage3 = waitUntil([this, pagerTextIs] {
        return m_bridge->pageCurrent() == 3 && pagerTextIs(QStringLiteral("3/5"));
    }, 3000, 80);
    pump(160);
    const int page3Strokes = m_overlay->strokeCount();
    if (sf.open(QIODevice::WriteOnly | QIODevice::Text)) {
        sf.write("2/5\n");
        sf.close();
    }
    const bool backPage2 = waitUntil([this, pagerTextIs] {
        return m_bridge->pageCurrent() == 2 && pagerTextIs(QStringLiteral("2/5"));
    }, 3000, 80);
    pump(160);
    rec(wrote3 && toPage3 && page2Strokes == 1 && page3Strokes == 0
            && backPage2 && m_overlay->strokeCount() == 1,
        QStringLiteral("放映按页墨迹：第 2 页笔迹在切到第 3 页时隐藏、切回第 2 页恢复"),
        QStringLiteral("p2=%1 p3=%2 back=%3 slideIndex=%4")
            .arg(page2Strokes).arg(page3Strokes).arg(backPage2 && m_overlay->strokeCount() == 1)
            .arg(m_overlay->m_slideIndex));
    capture(QStringLiteral("21_slideshow_page2_restored.png"));

    // 翻页按钮：直接向两侧伪玻璃翻页条发送真实鼠标按下/抬起事件，
    // 验证点击热区 -> QmlToolbar::pageFlipRequested -> MainWindow::flipSlide；
    // 隔离自测屏蔽 OS 按键注入。
    auto clickPager = [](QWidget *w, qreal fy) {
        if (!w) return false;
        const QPointF local(w->width() / 2.0, w->height() * fy);
        const QPointF global(w->mapToGlobal(local.toPoint()));
        QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, local, global, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(w, &press);
        QCoreApplication::sendEvent(w, &release);
        return true;
    };
    const int flipsBefore = m_w->m_ui3FlipCount;
    // 右侧翻页条下 1/3：下一页
    const bool nextClicked = clickPager(pagerR, 0.84);
    pump(220);
    const bool nextOk = m_w->m_ui3FlipCount == flipsBefore + 1 && m_w->m_ui3LastFlip == 1;
    // 左侧翻页条上 1/3：上一页
    const bool prevClicked = clickPager(pagerL, 0.16);
    pump(220);
    const bool prevOk = m_w->m_ui3FlipCount == flipsBefore + 2 && m_w->m_ui3LastFlip == -1;
    rec(nextClicked && prevClicked && nextOk && prevOk,
        QStringLiteral("点击右侧下方/左侧上方翻页热区 → 请求到达 MainWindow::flipSlide（+1/-1）"),
        QStringLiteral("flipCount=%1 last=%2").arg(m_w->m_ui3FlipCount).arg(m_w->m_ui3LastFlip));
    // 中间页数区不响应翻页，避免误触
    const int flipsMid = m_w->m_ui3FlipCount;
    clickPager(pagerR, 0.50);
    pump(160);
    rec(m_w->m_ui3FlipCount == flipsMid,
        QStringLiteral("翻页条中间页码区域不触发翻页（避免误触）"),
        QStringLiteral("flipCount=%1").arg(m_w->m_ui3FlipCount));
    info(QStringLiteral("UI3 selftest suppresses OS keybd_event; real PowerPoint key injection not executed on host desktop"));

    // 退出放映（先隐藏模拟窗口，随后点击退出放映）
    dummy->hide();
    pump(120);
    const int exitsBefore = m_w->m_ui3ExitCount;
    QQuickItem *exitBtn = findText(QStringLiteral("退出放映"));
    const bool clickedExit = clickQuickItem(exitBtn);
    waitUntil([this] { return !m_w->m_slideshow; }, 1000, 60);
    pump(650);
    rec(clickedExit && m_w->m_ui3ExitCount == exitsBefore + 1 && !m_w->m_slideshow
            && !m_bridge->slideshow()
            && pagerL && pagerR && !pagerL->isVisible() && !pagerR->isVisible(),
        QStringLiteral("点击“退出放映” → MainWindow::exitSlideshow 执行并退出放映状态，两侧翻页条隐藏"),
        QStringLiteral("exitCount=%1 slideshow=%2 pagerVisible=%3/%4")
            .arg(m_w->m_ui3ExitCount).arg(m_w->m_slideshow)
            .arg(pagerL && pagerL->isVisible()).arg(pagerR && pagerR->isVisible()));
#ifdef Q_OS_WIN
    const bool overlayPassthrough =
        (GetWindowLongPtr(reinterpret_cast<HWND>(m_overlay->winId()), GWL_EXSTYLE)
         & WS_EX_TRANSPARENT) != 0;
#else
    const bool overlayPassthrough = true;
#endif
    rec(m_overlay->tool() == Tool::Cursor && overlayPassthrough
            && m_overlay->strokeCount() == 0,
        QStringLiteral("退出放映收尾：切回鼠标、恢复穿透并清空墨迹"),
        QStringLiteral("tool=%1 transparent=%2 strokes=%3")
            .arg(toolName(m_overlay->tool())).arg(overlayPassthrough).arg(m_overlay->strokeCount()));
    rec(m_qt->isCollapsed() && !m_qt->isVisible() && visibleHandles().size() == 2,
        QStringLiteral("退出放映后工具栏自动贴边收起并显示两侧箭头（classic 对齐修复）"),
        QStringLiteral("collapsed=%1 visible=%2 handles=%3")
            .arg(m_qt->isCollapsed()).arg(m_qt->isVisible()).arg(visibleHandles().size()));
    capture(QStringLiteral("22_after_slideshow_collapsed.png"));
    dummy->deleteLater();
    pump(120);
    return true;
}

bool Ui3SelfTest::testStressAndGeometry() {
    if (!expandByHandle()) {
        rec(false, QStringLiteral("压力测试前展开工具栏失败"));
        return true;
    }
    const QRect sg = QGuiApplication::primaryScreen()->geometry();
    rec(m_qt->geometry().left() >= sg.left() && m_qt->geometry().right() <= sg.right()
            && m_qt->geometry().top() >= sg.top(),
        QStringLiteral("工具栏几何位于主屏范围内"),
        QStringLiteral("geo=(%1,%2 %3x%4) screen=%5x%6")
            .arg(m_qt->x()).arg(m_qt->y()).arg(m_qt->width()).arg(m_qt->height())
            .arg(sg.width()).arg(sg.height()));
    info(QStringLiteral("screens=%1（单屏环境；多显示器摆放/跨屏行为未验证）")
             .arg(QGuiApplication::screens().size()));
    info(QStringLiteral("DPI: logicalDpi=%1 dpr=%2 logicalScreen=%3x%4")
             .arg(QGuiApplication::primaryScreen()->logicalDotsPerInch())
             .arg(QGuiApplication::primaryScreen()->devicePixelRatio())
             .arg(sg.width()).arg(sg.height()));

    auto cycle = [&](int i) {
        openPopupByTip(QStringLiteral("批注颜色"), QStringLiteral("color"));
        closePopup();
        if (i % 2 == 0) collapseByToolbarButton();
        else {
            QQuickItem *btn = findTip(QStringLiteral("收起工具栏"));
            clickQuickItem(btn);
            waitUntil([this] { return m_qt->isCollapsed() && !m_qt->isVisible(); }, 900);
            pump(180);
        }
        expandByHandle();
    };
    // 预热 2 轮，消除首次弹层/缓存分配一次性增长
    for (int i = 0; i < 2; ++i) cycle(i);
    const ProcStats base = sampleStats();
    for (int i = 0; i < 12; ++i) cycle(i);
    const ProcStats end = sampleStats();
    const qint64 dPriv = static_cast<qint64>(end.privateBytes) - static_cast<qint64>(base.privateBytes);
    const qint64 dWs = static_cast<qint64>(end.workingSet) - static_cast<qint64>(base.workingSet);
    const qint64 dHandle = static_cast<qint64>(end.handles) - static_cast<qint64>(base.handles);
    const qint64 dGdi = static_cast<qint64>(end.gdi) - static_cast<qint64>(base.gdi);
    const qint64 dUser = static_cast<qint64>(end.user) - static_cast<qint64>(base.user);
    info(QStringLiteral("stress stats base: private=%1KB ws=%2KB handles=%3 gdi=%4 user=%5")
             .arg(base.privateBytes / 1024).arg(base.workingSet / 1024)
             .arg(base.handles).arg(base.gdi).arg(base.user));
    info(QStringLiteral("stress stats 12 cycles: private=%1KB ws=%2KB handles=%3 gdi=%4 user=%5 (delta priv=%6KB ws=%7KB handles=%8 gdi=%9 user=%10)")
             .arg(end.privateBytes / 1024).arg(end.workingSet / 1024)
             .arg(end.handles).arg(end.gdi).arg(end.user)
             .arg(dPriv / 1024).arg(dWs / 1024).arg(dHandle).arg(dGdi).arg(dUser));
    rec(dHandle <= 30 && dGdi <= 30 && dUser <= 30,
        QStringLiteral("12 轮展开/收起+弹层压力后句柄与 GDI/USER 对象无持续泄漏"),
        QStringLiteral("dHandle=%1 dGdi=%2 dUser=%3").arg(dHandle).arg(dGdi).arg(dUser));
    rec(dPriv <= 32LL * 1024 * 1024 && dWs <= 40LL * 1024 * 1024,
        QStringLiteral("12 轮压力后内存增长在自动化阈值内（加速压力，非小时级耐久）"),
        QStringLiteral("dPrivate=%1KB dWorkingSet=%2KB").arg(dPriv / 1024).arg(dWs / 1024));
    rec(m_qt->isVisible() && !m_qt->isCollapsed(),
        QStringLiteral("压力测试后工具栏保持可见展开"));
    capture(QStringLiteral("23_stress_final_toolbar.png"));
    return true;
}

bool Ui3SelfTest::testMajorUpdateDialog() {
    // LumaInk v1.3 重大更新弹窗：按版本记录不再提示；忽略本次不写配置；不再提示写入 v1.3 键后跳过。
    {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.remove(QStringLiteral("ui/majorUpdateDismissed"));
        st.remove(QStringLiteral("ui/majorUpdateDismissedVersion"));
        st.sync();
    }
    if (m_w->m_majorUpdateDialog) {
        delete m_w->m_majorUpdateDialog;
        m_w->m_majorUpdateDialog = nullptr;
    }
    m_w->showMajorUpdateIfNeeded();
    pump(320);
    MajorUpdateDialog *dlg = m_w->m_majorUpdateDialog;
    QQuickWidget *view = dlg ? dlg->findChild<QQuickWidget *>() : nullptr;
    QQuickItem *dropped = view ? view->rootObject() : nullptr;
    rec(dlg && dlg->isVisible() && view && dropped
            && dropped->objectName() == QStringLiteral("wgrMajorUpdate")
            && dropped->property("liquidGlass").toBool()
            && dropped->property("darkMode").toBool() == m_bridge->darkMode()
            && dlg->width() == 560 && dlg->height() == 560,
        QStringLiteral("首次打开显示 Liquid Glass“重大更新”弹窗（560x560，主题同步）"),
        QStringLiteral("visible=%1 root=%2 liquidGlass=%3 dark=%4 size=%5x%6")
            .arg(dlg && dlg->isVisible())
            .arg(dropped ? dropped->objectName() : QString())
            .arg(dropped ? dropped->property("liquidGlass").toBool() : false)
            .arg(dropped ? dropped->property("darkMode").toBool() : false)
            .arg(dlg ? dlg->width() : -1).arg(dlg ? dlg->height() : -1));

    auto findDlgChild = [](QQuickItem *root, const QString &text, const QString &objName) -> QQuickItem * {
        if (!root) return nullptr;
        QList<QQuickItem *> stack{root};
        while (!stack.isEmpty()) {
            QQuickItem *it = stack.takeLast();
            if (!objName.isEmpty() && it->objectName() == objName) return it;
            if (objName.isEmpty() && it->property("text").toString() == text) return it;
            for (QQuickItem *c : it->childItems()) stack << c;
        }
        return nullptr;
    };
    QQuickItem *titleItem = findDlgChild(dropped, QStringLiteral("重大更新"), QString());
    QQuickItem *subtitleItem = findDlgChild(dropped, QStringLiteral("LumaInk v1.3"), QString());
    QQuickItem *brandCard = findDlgChild(dropped, QStringLiteral("品牌全新升级"), QString());
    QQuickItem *themeCard = findDlgChild(dropped, QStringLiteral("深浅主题跟随系统"), QString());
    QQuickItem *restartCard = findDlgChild(dropped, QStringLiteral("托盘新增“重启 LumaInk”"), QString());
    QQuickItem *cleanCard = findDlgChild(dropped, QStringLiteral("设置中心外观精简"), QString());
    QQuickItem *ignoreBtn = findDlgChild(dropped, QString(), QStringLiteral("btnIgnoreOnce"));
    QQuickItem *neverBtn = findDlgChild(dropped, QString(), QStringLiteral("btnNeverRemind"));
    QQuickItem *ignoreLabel = ignoreBtn ? findDlgChild(ignoreBtn, QStringLiteral("忽略本次"), QString()) : nullptr;
    QQuickItem *neverLabel = neverBtn ? findDlgChild(neverBtn, QStringLiteral("不再提示"), QString()) : nullptr;
    rec(titleItem && subtitleItem && brandCard && themeCard && restartCard && cleanCard
            && ignoreLabel && neverLabel,
        QStringLiteral("弹窗包含标题“重大更新”、LumaInk v1.3、4 项更新卡片及两个底部选项"),
        QStringLiteral("title=%1 subtitle=%2 cards=%3/4 ignore=%4 never=%5")
            .arg(titleItem != nullptr).arg(subtitleItem != nullptr)
            .arg((brandCard ? 1 : 0) + (themeCard ? 1 : 0) + (restartCard ? 1 : 0) + (cleanCard ? 1 : 0))
            .arg(ignoreLabel != nullptr).arg(neverLabel != nullptr));
    if (dlg && view && dropped) {
        QPixmap shot = dlg->grab();
        shot.save(QDir(m_out).filePath(QStringLiteral("25_major_update.png")));
    }

    auto clickDlgItem = [&](QQuickItem *it) -> bool {
        if (!it || !view || !effVisible(it)) return false;
        const QPointF scene = it->mapToScene(QPointF(it->width() / 2.0, it->height() / 2.0));
        const QPointF global = view->mapToGlobal(scene.toPoint());
        QMouseEvent press(QEvent::MouseButtonPress, scene, global, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, scene, global, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &press);
        QCoreApplication::sendEvent(view, &release);
        pump(220);
        return true;
    };

    // 忽略本次：不写配置，下次启动仍弹出
    const bool ignoreClicked = clickDlgItem(ignoreBtn);
    const bool ignoreDismissed = m_w->m_majorUpdateDialog == nullptr;
    const bool noConfigAfterIgnore =
        QSettings(settingsPath(), QSettings::IniFormat)
            .value(QStringLiteral("ui/majorUpdateDismissedVersion")).toString()
            != QLatin1String("1.3");
    rec(ignoreClicked && ignoreDismissed && noConfigAfterIgnore,
        QStringLiteral("点击“忽略本次”→ 关闭弹窗且不写 1.3 持久化键（下次启动仍弹出）"),
        QStringLiteral("clicked=%1 dismissed=%2 savedKey=%3")
            .arg(ignoreClicked).arg(ignoreDismissed).arg(!noConfigAfterIgnore));

    // 旧版本“不再提示”bool 不应屏蔽 v1.3 重大更新弹窗
    {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.setValue(QStringLiteral("ui/majorUpdateDismissed"), true);
        st.sync();
    }
    m_w->showMajorUpdateIfNeeded();
    pump(260);
    rec(m_w->m_majorUpdateDialog != nullptr,
        QStringLiteral("旧版 ui/majorUpdateDismissed=true 不屏蔽 LumaInk v1.3 重大更新弹窗"));
    if (m_w->m_majorUpdateDialog) {
        delete m_w->m_majorUpdateDialog;
        m_w->m_majorUpdateDialog = nullptr;
    }
    {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.remove(QStringLiteral("ui/majorUpdateDismissed"));
        st.sync();
    }

    // 再次调用模拟下次启动：仍会显示
    m_w->showMajorUpdateIfNeeded();
    pump(300);
    MajorUpdateDialog *dlg2 = m_w->m_majorUpdateDialog;
    QQuickWidget *view2 = dlg2 ? dlg2->findChild<QQuickWidget *>() : nullptr;
    QQuickItem *root2 = view2 ? view2->rootObject() : nullptr;
    QQuickItem *never2 = findDlgChild(root2, QString(), QStringLiteral("btnNeverRemind"));
    rec(dlg2 && dlg2->isVisible() && never2,
        QStringLiteral("选择“忽略本次”后再次打开仍会弹出“重大更新”弹窗"));

    view = view2;
    const bool neverClicked = clickDlgItem(never2);
    const bool savedAfterNever = QSettings(settingsPath(), QSettings::IniFormat)
                                     .value(QStringLiteral("ui/majorUpdateDismissedVersion")).toString()
                                     == QLatin1String("1.3");
    rec(neverClicked && m_w->m_majorUpdateDialog == nullptr && savedAfterNever,
        QStringLiteral("点击“不再提示”→ 写入 ui/majorUpdateDismissedVersion=1.3 并关闭"),
        QStringLiteral("clicked=%1 dismissed=%2 saved=%3")
            .arg(neverClicked).arg(m_w->m_majorUpdateDialog == nullptr).arg(savedAfterNever));

    m_w->showMajorUpdateIfNeeded();
    pump(220);
    rec(m_w->m_majorUpdateDialog == nullptr,
        QStringLiteral("已选择“不再提示”后，v1.3 后续启动不再显示重大更新弹窗"));

    // 清理测试隔离配置，避免影响其他用例
    {
        QSettings st(settingsPath(), QSettings::IniFormat);
        st.remove(QStringLiteral("ui/majorUpdateDismissed"));
        st.remove(QStringLiteral("ui/majorUpdateDismissedVersion"));
        st.sync();
    }
    return true;
}

bool Ui3SelfTest::testExitViaMenu() {
    // 最终把主题切到浅色，用于验证“菜单切换主题 → 持久化 → 重启恢复”
    if (!openPopupByTip(QStringLiteral("更多功能"), QStringLiteral("menu"))) {
        rec(false, QStringLiteral("退出前打开主菜单失败"));
        return true;
    }
    if (m_bridge->darkMode()) {
        QQuickItem *themeItem = findText(QStringLiteral("切换主题"));
        clickQuickItem(themeItem);
        pump(240);
    }
    const bool lightOk = !m_bridge->darkMode() && mainGlassTint().red() > 200
                         && settingsString(QStringLiteral("ui/theme")) == QStringLiteral("light");
    rec(lightOk, QStringLiteral("退出前将主题切为浅色并即时持久化 ui/theme=light"),
        QStringLiteral("darkMode=%1 settings=%2")
            .arg(m_bridge->darkMode()).arg(settingsString(QStringLiteral("ui/theme"))));
    capture(QStringLiteral("24_menu_light_final.png"));
    m_expectedTheme = QStringLiteral("light");
    m_expectedColor = m_overlay->color();
    m_expectedWidth = m_overlay->penWidth();
    m_expectedLastTool = static_cast<int>(Tool::Pen);
    m_expectedAutostart = true;

    closePopup();
    pump(120);
    QAction *actQuit = trayAction(QStringLiteral("退出 LumaInk"));
    rec(actQuit != nullptr, QStringLiteral("找到托盘菜单“退出 LumaInk”（主菜单不再提供退出）"));
    if (!actQuit) return false;
    m_exitRequestedByTest = true;
    m_running = false;
    // UI-5：退出 WGR 仅走托盘菜单；onQuit 保存 pen/color、pen/width、ui/lastTool 并退出
    actQuit->trigger();
    // 不再执行后续步骤；事件循环将在返回后退出
    return true;
}

bool Ui3SelfTest::testResumeChecks() {
    const QColor expColor(settingsString(QStringLiteral("pen/color"), QStringLiteral("#FF3B30")));
    const qreal expWidth = settingsDouble(QStringLiteral("pen/width"), 4.0);
    const int expToolRaw = settingsValue(QStringLiteral("ui/lastTool"), 1).toInt();
    const Tool expTool = (expToolRaw == static_cast<int>(Tool::Cursor))
                             ? Tool::Pen : static_cast<Tool>(expToolRaw);
    const bool expAuto = settingsBool(QStringLiteral("ui/autostart"), false);
    const QString expTheme = settingsString(QStringLiteral("ui/theme"), QStringLiteral("dark"));
    m_expectedColor = expColor;
    m_expectedWidth = expWidth;
    m_expectedLastTool = static_cast<int>(expTool);
    m_expectedAutostart = expAuto;
    m_expectedTheme = expTheme;

    rec(m_qt->isCollapsed() && !m_qt->isVisible(),
        QStringLiteral("重启后初始仍为贴边收起"));
    rec(expandByHandle(), QStringLiteral("重启后点击贴边箭头展开"));
    rec(m_overlay->tool() == Tool::Cursor && m_bridge->qmlTool() == 2,
        QStringLiteral("重启后初始为鼠标模式（点击穿透）"));

    rec(QColor(m_bridge->currentColor()).name() == expColor.name()
            && m_overlay->color().name() == expColor.name(),
        QStringLiteral("重启恢复上次退出保存的笔色"),
        QStringLiteral("settings=%1 bridge=%2 overlay=%3")
            .arg(expColor.name(), QColor(m_bridge->currentColor()).name(), m_overlay->color().name()));
    rec(qAbs(m_bridge->brushWidth() - expWidth) < 0.05
            && qAbs(m_overlay->penWidth() - expWidth) < 0.05,
        QStringLiteral("重启恢复上次退出保存的线宽"),
        QStringLiteral("settings=%1 bridge=%2 overlay=%3")
            .arg(expWidth).arg(m_bridge->brushWidth()).arg(m_overlay->penWidth()));
    const bool expectLight = expTheme == QStringLiteral("light");
    const QColor tint = mainGlassTint();
    rec(m_bridge->darkMode() == !expectLight
            && (expectLight ? tint.red() > 200 : tint.red() < 100),
        QStringLiteral("重启恢复上次退出保存的主题（QML 渲染与 bridge 一致）"),
        QStringLiteral("settings=%1 darkMode=%2 tint.r=%3")
            .arg(expTheme).arg(m_bridge->darkMode()).arg(tint.red()));
    QAction *actAuto = trayAction(QStringLiteral("开机自启"));
    rec(m_bridge->autostart() == expAuto && actAuto && actAuto->isChecked() == expAuto,
        QStringLiteral("重启恢复开机自启状态并同步 QML 与托盘勾选"),
        QStringLiteral("settings=%1 bridge=%2 tray=%3")
            .arg(expAuto).arg(m_bridge->autostart()).arg(actAuto ? actAuto->isChecked() : -1));

    QAction *actToggle = trayAction(QStringLiteral("开始 / 停止批注"));
    rec(actToggle != nullptr, QStringLiteral("找到托盘开始/停止批注动作"));
    if (actToggle) {
        actToggle->trigger();
        pump(220);
        rec(m_overlay->tool() == expTool,
            QStringLiteral("重启后托盘切换批注恢复上次保存的绘制工具"),
            QStringLiteral("expected=%1 actual=%2")
                .arg(toolName(expTool)).arg(toolName(m_overlay->tool())));
        actToggle->trigger();
        pump(200);
        rec(m_overlay->tool() == Tool::Cursor,
            QStringLiteral("再次托盘切换回到鼠标模式"));
    }

    // 打开笔刷面板/颜色面板确认 UI 控件恢复的是保存值
    if (openPopupByTip(QStringLiteral("笔刷设置"), QStringLiteral("brush"))) {
        QQuickItem *slider = findSlider();
        rec(slider && qAbs(slider->property("value").toReal() - expWidth) < 0.06
                && findText(QString::number(expWidth, 'f', 1) + QStringLiteral(" px")) != nullptr,
            QStringLiteral("重启后笔刷面板滑块与数值 pill 反映保存线宽"),
            QStringLiteral("slider=%1 expected=%2")
                .arg(slider ? slider->property("value").toReal() : -1.0).arg(expWidth));
    }
    if (openPopupByTip(QStringLiteral("批注颜色"), QStringLiteral("color"))) {
        const QString hex = expColor.name().toUpper();
        QQuickItem *hexLabel = findText(hex);
        rec(hexLabel != nullptr,
            QStringLiteral("重启后颜色面板当前墨水读数反映保存笔色"),
            QStringLiteral("expected=%1").arg(hex));
    }
    capture(QStringLiteral("resume_01_loaded_state.png"));
    closePopup();

    QAction *actQuit = trayAction(QStringLiteral("退出 LumaInk"));
    rec(actQuit != nullptr, QStringLiteral("找到托盘退出 LumaInk 动作"));
    if (!actQuit) return false;
    m_exitRequestedByTest = true;
    m_running = false;
    actQuit->trigger();   // onQuit -> qApp->quit()
    return true;
}

bool Ui3SelfTest::finishAfterExec(int exitCode) {
    if (m_finished) return m_fail == 0 && m_abortReason.isEmpty();
    m_finished = true;
    rec(m_exitRequestedByTest,
        QStringLiteral("由测试流程触发退出动作"),
        QStringLiteral("exitRequested=%1 exitCode=%2")
            .arg(m_exitRequestedByTest).arg(exitCode));
    rec(exitCode == 0, QStringLiteral("候选进程正常退出（exit code 0）"),
        QStringLiteral("exitCode=%1").arg(exitCode));

    // 退出后（onQuit 已写入）核对 settings.ini 持久化
    const QColor savedColor(settingsString(QStringLiteral("pen/color")));
    const qreal savedWidth = settingsDouble(QStringLiteral("pen/width"), -1.0);
    const int savedTool = settingsValue(QStringLiteral("ui/lastTool"), -1).toInt();
    const QString savedTheme = settingsString(QStringLiteral("ui/theme"));
    const bool savedAuto = settingsBool(QStringLiteral("ui/autostart"), !m_expectedAutostart);
    rec(savedColor.name() == m_expectedColor.name()
            && qAbs(savedWidth - m_expectedWidth) < 0.05
            && savedTool == m_expectedLastTool,
        QStringLiteral("退出后 settings.ini 落盘 pen/color、pen/width、ui/lastTool"),
        QStringLiteral("color=%1 (exp %2) width=%3 (exp %4) lastTool=%5 (exp %6)")
            .arg(savedColor.name(), m_expectedColor.name())
            .arg(savedWidth).arg(m_expectedWidth).arg(savedTool).arg(m_expectedLastTool));
    rec(savedTheme == m_expectedTheme && savedAuto == m_expectedAutostart,
        QStringLiteral("退出后 settings.ini 保留 ui/theme 与 ui/autostart"),
        QStringLiteral("theme=%1 (exp %2) autostart=%3 (exp %4)")
            .arg(savedTheme, m_expectedTheme).arg(savedAuto).arg(m_expectedAutostart));
    rec(settingsBool(QStringLiteral("ui/manageAutostart"), true) == false,
        QStringLiteral("候选设置保护：ui/manageAutostart 仍为 false（未写真实 Run 键）"));

    // QML/Qt 警告统计（main.cpp 的消息处理器写入 candidate_run.log）
    QFile lf(QDir(m_out).filePath(QStringLiteral("candidate_run.log")));
    int warnCount = 0;
    QStringList warns;
    if (lf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream ts(&lf);
        ts.setEncoding(QStringConverter::Utf8);
        while (!ts.atEnd()) {
            const QString line = ts.readLine();
            if (line.contains(QStringLiteral("[WARN]"))) {
                ++warnCount;
                if (warns.size() < 8) warns << line;
            }
        }
    }
    rec(warnCount == 0,
        QStringLiteral("候选 EXE 运行日志无 Qt/QML 警告"),
        QStringLiteral("warnings=%1 %2").arg(warnCount).arg(warns.join(QStringLiteral(" || "))));

    finalizeReport();
    return m_fail == 0 && m_abortReason.isEmpty();
}

void Ui3SelfTest::finalizeReport() {
    writeLine(QStringLiteral("UI3 SELFTEST RESULT: %1 passed, %2 failed")
                  .arg(m_pass).arg(m_fail));
    if (!m_abortReason.isEmpty())
        writeLine(QStringLiteral("[ABORT] ") + m_abortReason);
    writeLine(QStringLiteral("UI3 SELFTEST FINISHED"));
    QFile f(QDir(m_out).filePath(QStringLiteral("ui3_result.txt")));
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&f);
        ts.setEncoding(QStringConverter::Utf8);
        ts << (m_fail == 0 && m_abortReason.isEmpty() ? "PASS" : "FAIL") << "\n"
           << m_pass << " " << m_fail << "\n";
    }
}