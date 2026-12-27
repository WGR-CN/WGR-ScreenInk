// WGR - Writing Glass Realtime | GPL-3.0-or-later
// Settings-2 进程内自测实现（见 Settings2SelfTest.h）。
#include "Settings2SelfTest.h"

#include "Common.h"
#include "MainWindow.h"
#include "Overlay.h"
#include "QmlToolbar.h"
#include "ToolbarShell.h"
#include "WgrBridge.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWidget>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QVariant>
#include <QWidget>
#include <cmath>

namespace {

class DummySlideshowWindow : public QWidget {
public:
    explicit DummySlideshowWindow(QWidget *parent = nullptr) : QWidget(parent) {
        setWindowTitle(QStringLiteral("PowerPoint 幻灯片放映"));
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setGeometry(60, 40, 720, 460);
    }
};

} // namespace

Settings2SelfTest::Settings2SelfTest(MainWindow *mw, const QString &outDir, bool resumeMode,
                                     QObject *parent)
    : QObject(parent), m_w(mw), m_out(outDir), m_resume(resumeMode) {}

Settings2SelfTest::~Settings2SelfTest() = default;

QString Settings2SelfTest::toolName(int t) {
    switch (t) {
    case 0: return QStringLiteral("Cursor");
    case 1: return QStringLiteral("Pen");
    case 2: return QStringLiteral("Highlighter");
    case 3: return QStringLiteral("Eraser");
    }
    return QStringLiteral("?");
}

void Settings2SelfTest::writeLine(const QString &line) {
    m_report << line;
    qInfo().noquote() << line;
    QFile f(QDir(m_out).filePath(QStringLiteral("settings2_selftest_report.txt")));
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts.setEncoding(QStringConverter::Utf8);
        ts << line << "\n";
    }
}

void Settings2SelfTest::rec(bool ok, const QString &name, const QString &detail) {
    if (ok) ++m_pass; else ++m_fail;
    QString line = QStringLiteral("[%1] %2").arg(ok ? QStringLiteral("PASS")
                                                     : QStringLiteral("FAIL"), name);
    if (!detail.isEmpty()) line += QStringLiteral(" | ") + detail;
    writeLine(line);
}

void Settings2SelfTest::info(const QString &text) {
    writeLine(QStringLiteral("[INFO] ") + text);
}

void Settings2SelfTest::pump(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

void Settings2SelfTest::failAndQuit(const QString &why) {
    m_abortReason = why;
    rec(false, QStringLiteral("测试中止"), why);
    m_running = false;
    if (QCoreApplication::instance()) QCoreApplication::quit();
}

bool Settings2SelfTest::effVisible(QQuickItem *it) const {
    if (!it) return false;
    for (QQuickItem *p = it; p; p = p->parentItem()) {
        if (!p->isVisible() || p->opacity() <= 0.001) return false;
    }
    return true;
}

void Settings2SelfTest::collectItems(QQuickItem *it, QList<QQuickItem *> &out,
                                     bool visibleOnly) const {
    if (!it) return;
    if (!visibleOnly || effVisible(it)) out << it;
    for (QQuickItem *c : it->childItems()) collectItems(c, out, visibleOnly);
}

QList<QQuickItem *> Settings2SelfTest::allItems(bool visibleOnly) const {
    QList<QQuickItem *> out;
    if (m_root) collectItems(m_root, out, visibleOnly);
    return out;
}

QQuickItem *Settings2SelfTest::findItem(const std::function<bool(QQuickItem *)> &pred,
                                        bool visibleOnly) const {
    for (QQuickItem *it : allItems(visibleOnly)) {
        if (pred(it)) return it;
    }
    return nullptr;
}

QList<QQuickItem *> Settings2SelfTest::findAllItems(
    const std::function<bool(QQuickItem *)> &pred, bool visibleOnly) const {
    QList<QQuickItem *> out;
    for (QQuickItem *it : allItems(visibleOnly)) {
        if (pred(it)) out << it;
    }
    return out;
}

QQuickItem *Settings2SelfTest::findByName(const QString &name) const {
    return findItem([&](QQuickItem *it) { return it->objectName() == name; }, false);
}

QQuickItem *Settings2SelfTest::findText(const QString &text, bool exact) const {
    return findItem([&](QQuickItem *it) {
        const QString t = it->property("text").toString();
        return exact ? (t == text) : t.startsWith(text);
    });
}

QQuickItem *Settings2SelfTest::findChoiceOption(const QString &choiceName,
                                                const QString &optionText) const {
    QQuickItem *choice = findByName(choiceName);
    if (!choice) return nullptr;
    QList<QQuickItem *> list;
    collectItems(choice, list, false);
    for (QQuickItem *it : list) {
        if (it->objectName() == QLatin1String("choiceOption")
            && it->property("optionText").toString() == optionText) {
            return it;
        }
    }
    return nullptr;
}

QList<QQuickItem *> Settings2SelfTest::findSwitches() const {
    return findAllItems([](QQuickItem *it) {
        return it->property("checked").isValid()
               && qRound(it->width()) == 39 && qRound(it->height()) == 24;
    });
}

int Settings2SelfTest::countVisibleText(const QString &text) const {
    return findAllItems([&](QQuickItem *it) {
        return it->property("text").toString() == text;
    }).size();
}

int Settings2SelfTest::countChoices() const {
    return findAllItems([](QQuickItem *it) {
        return it->property("options").isValid();
    }).size();
}

bool Settings2SelfTest::scrollToItem(QQuickItem *it) {
    QQuickItem *flick = findByName(QStringLiteral("settingsFlick"));
    if (!flick || !it) return false;
    const qreal contentY = flick->property("contentY").toReal();
    const qreal h = flick->height();
    const qreal ch = flick->property("contentHeight").toReal();
    const QPointF itemScene = it->mapToScene(QPointF(it->width() / 2.0, it->height() / 2.0));
    const QPointF flickScene = flick->mapToScene(QPointF(0, 0));
    const qreal itemContentY = itemScene.y() - flickScene.y() + contentY;
    const qreal maxY = qMax(0.0, ch - h);
    qreal desired = qBound(0.0, itemContentY - h / 2.0, maxY);
    // 目标本身高于视口时靠上对齐，避免裁掉顶部
    if (it->height() > h) desired = qBound(0.0, itemContentY - it->height() / 2.0, maxY);
    flick->setProperty("contentY", desired);
    pump(160);
    return true;
}

void Settings2SelfTest::scrollTop() {
    QQuickItem *flick = findByName(QStringLiteral("settingsFlick"));
    if (flick) flick->setProperty("contentY", 0.0);
    pump(120);
}

bool Settings2SelfTest::clickQuickItemAt(QQuickItem *it, const QPointF &local) {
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

bool Settings2SelfTest::clickQuickItem(QQuickItem *it) {
    if (!it) return false;
    return clickQuickItemAt(it, QPointF(it->width() / 2.0, it->height() / 2.0));
}

bool Settings2SelfTest::clickNav(int index) {
    QQuickItem *item = findByName(QStringLiteral("settingsNavItem%1").arg(index));
    if (!item) return false;
    const bool ok = clickQuickItem(item);
    pump(260);
    return ok;
}

bool Settings2SelfTest::clickChoiceOption(const QString &choiceName, const QString &optionText) {
    QQuickItem *opt = findChoiceOption(choiceName, optionText);
    if (!opt) return false;
    scrollToItem(opt);
    opt = findChoiceOption(choiceName, optionText);
    if (!opt) return false;
    const bool ok = clickQuickItem(opt);
    pump(220);
    return ok;
}

bool Settings2SelfTest::clickSwatch(const QString &hex) {
    QString name = QStringLiteral("penSwatch") + hex.toUpper();
    name.remove(QLatin1Char('#'));
    QQuickItem *sw = findByName(name);
    if (!sw) return false;
    scrollToItem(sw);
    sw = findByName(name);
    if (!sw) return false;
    const bool ok = clickQuickItem(sw);
    pump(220);
    return ok;
}

bool Settings2SelfTest::clickButton(const QString &objectName) {
    QQuickItem *btn = findByName(objectName);
    if (!btn) return false;
    scrollToItem(btn);
    btn = findByName(objectName);
    if (!btn) return false;
    const bool ok = clickQuickItem(btn);
    pump(240);
    return ok;
}

void Settings2SelfTest::gotoPage(int index) {
    clickNav(index);
    scrollTop();
    pump(160);
}

QString Settings2SelfTest::settingsPath() const {
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("settings.ini"));
}

QVariant Settings2SelfTest::settingsValue(const QString &key, const QVariant &def) const {
    QSettings s(settingsPath(), QSettings::IniFormat);
    return s.value(key, def);
}

bool Settings2SelfTest::settingsBool(const QString &key, bool def) const {
    return settingsValue(key, def).toBool();
}

QString Settings2SelfTest::settingsString(const QString &key, const QString &def) const {
    return settingsValue(key, def).toString();
}

qreal Settings2SelfTest::settingsDouble(const QString &key, qreal def) const {
    return settingsValue(key, def).toDouble();
}

QAction *Settings2SelfTest::trayAction(const QString &prefix) const {
    if (!m_w->m_trayMenu) return nullptr;
    for (QAction *a : m_w->m_trayMenu->actions()) {
        if (a && a->text().startsWith(prefix)) return a;
    }
    return nullptr;
}

bool Settings2SelfTest::openSettingsViaTray() {
    QAction *act = trayAction(QStringLiteral("设置"));
    if (!act) return false;
    act->trigger();
    const bool opened = waitUntil([this] {
        return m_bridge->popupOpen() == QLatin1String("settings");
    }, 1200);
    waitUntil([this] { return m_qt->height() == 508; }, 1200);
    pump(260);
    return opened && m_bridge->popupOpen() == QLatin1String("settings");
}

void Settings2SelfTest::closePopup() {
    if (m_bridge) m_bridge->closePopup();
    waitUntil([this] { return m_bridge->popupOpen().isEmpty(); }, 800);
    pump(220);
}

bool Settings2SelfTest::capture(const QString &name) {
    if (!m_qt || !m_view) return false;
    pump(180);
    const qreal dpr = m_view->devicePixelRatioF() > 0.1 ? m_view->devicePixelRatioF() : 1.0;
    QImage canvas(QSize(qRound(960 * dpr), qRound(680 * dpr)), QImage::Format_ARGB32_Premultiplied);
    canvas.setDevicePixelRatio(dpr);
    canvas.fill(QColor("#22364A"));
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing, true);
    // 中性「复杂桌面」测试底：渐变 + 文档窗口 + 彩色块，用于目检设置中心文字对比度，
    // 不冒充真实桌面捕获（真实桌面捕获证据由 UI-4.1 realcap 单独提供）。
    QLinearGradient bg(0, 0, 960, 680);
    bg.setColorAt(0.0, QColor("#2B4C7E"));
    bg.setColorAt(0.45, QColor("#4A6FA5"));
    bg.setColorAt(1.0, QColor("#142B43"));
    p.fillRect(QRectF(0, 0, 960, 680), bg);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 28));
    p.drawRoundedRect(QRectF(40, 46, 520, 590), 14, 14);
    p.setBrush(QColor(255, 255, 255, 225));
    p.drawRoundedRect(QRectF(72, 74, 456, 300), 10, 10);
    p.setBrush(QColor("#F2FAF9"));
    p.drawRoundedRect(QRectF(72, 398, 456, 190), 10, 10);
    for (int i = 0; i < 7; ++i) {
        p.setBrush(i % 2 ? QColor("#D8E4F0") : QColor("#C3D4E6"));
        p.drawRoundedRect(QRectF(96, 108 + i * 32, 300 - (i % 3) * 40, 10), 5, 5);
    }
    p.setBrush(QColor("#FF9F0A"));
    p.drawEllipse(QPointF(720, 150), 92, 92);
    p.setBrush(QColor("#0E9C94"));
    p.drawEllipse(QPointF(820, 540), 130, 130);
    p.setBrush(QColor("#E85D75"));
    p.drawRoundedRect(QRectF(610, 300, 280, 180), 18, 18);
    p.setBrush(QColor(20, 28, 36, 150));
    p.drawRoundedRect(QRectF(628, 322, 160, 14), 7, 7);
    p.setBrush(QColor(255, 255, 255, 120));
    p.drawRoundedRect(QRectF(628, 350, 220, 8), 4, 4);
    p.drawRoundedRect(QRectF(628, 368, 180, 8), 4, 4);

    QImage win;
    if (m_qt->glassLive()) win = m_qt->glassGrabFramebuffer();
    if (win.isNull()) win = m_view->grabFramebuffer();
    if (win.isNull()) {
        win = QImage(QSize(qRound(m_view->width() * dpr), qRound(m_view->height() * dpr)),
                     QImage::Format_ARGB32_Premultiplied);
        win.fill(Qt::transparent);
        m_view->render(&win, QPoint(), QRegion(), QWidget::DrawChildren);
    }
    if (!win.isNull()) {
        const QRectF dst((960 - 656) / 2.0, (680 - 508) / 2.0, 656, 508);
        p.drawImage(dst, win);
    }
    p.end();
    const QString path = QDir(m_out).filePath(name);
    const bool ok = canvas.save(path);
    if (!ok) qWarning().noquote() << "Settings-2 capture save failed:" << path;
    return ok;
}

void Settings2SelfTest::captureTour(const QString &theme) {
    static const char *slugs[] = {"general", "appearance", "annotation",
                                  "gesture", "shortcuts", "about"};
    for (int i = 0; i < 6; ++i) {
        gotoPage(i);
        const QString file = QStringLiteral("settings2_%1_%2.png")
                                 .arg(theme, QString::fromLatin1(slugs[i]));
        const bool ok = capture(file);
        rec(ok, QStringLiteral("截图 %1/%2 已保存").arg(theme, QString::fromLatin1(slugs[i])),
            file);
    }
}

void Settings2SelfTest::start() {
    if (m_running) return;
    m_running = true;
    QDir().mkpath(m_out);
    QFile::remove(QDir(m_out).filePath(QStringLiteral("settings2_selftest_report.txt")));
    writeLine(QStringLiteral("SETTINGS2 SELFTEST (%1)").arg(m_resume ? QStringLiteral("resume")
                                                                     : QStringLiteral("main")));
    writeLine(QStringLiteral("EXE: %1").arg(QCoreApplication::applicationFilePath()));
    writeLine(QStringLiteral("SETTINGS: %1").arg(settingsPath()));
    writeLine(QStringLiteral("SCREEN: %1x%2 dpr=%3 QT_SCALE_FACTOR=%4")
                  .arg(QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry().width() : -1)
                  .arg(QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry().height() : -1)
                  .arg(QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : -1.0)
                  .arg(qEnvironmentVariable("QT_SCALE_FACTOR")));

    m_w->m_ui3BlockOsInput = true;
    m_overlay = m_w->m_overlay;
    m_qt = m_w->m_toolbar ? m_w->m_toolbar->modernToolbar() : nullptr;
    if (!m_qt) {
        failAndQuit(QStringLiteral("未找到 modern QmlToolbar（需要 ui/mode=modern 且 CONFIG+=m3）"));
        return;
    }
    m_view = m_qt->findChild<QQuickWidget *>();
    m_bridge = m_qt->findChild<WgrBridge *>();
    m_root = m_view ? m_view->rootObject() : nullptr;
    if (!m_view || !m_bridge || !m_root || !m_overlay) {
        failAndQuit(QStringLiteral("候选关键对象缺失 view/bridge/root/overlay"));
        return;
    }
    rec(true, QStringLiteral("发现 modern QmlToolbar / Overlay / WgrBridge"),
        QStringLiteral("glassMode=%1 live=%2 backend=%3")
            .arg(m_bridge->glassMode()).arg(m_bridge->liveBackdrop() ? 1 : 0)
            .arg(m_bridge->glassBackend()));
    if (m_resume) runResumeFlow();
    else runMainFlow();
}

void Settings2SelfTest::runMainFlow() {
    if (!testStartupAndOpen()) return;
    if (!testGeneralPage()) return;
    if (!testAnnotationPage()) return;
    if (!testAppearanceThemeAndTour()) return;
    if (!testGestureAndShortcuts()) return;
    if (!testAboutResetAndDiagnostics()) return;
    if (!testSlideshowAutoBehavior()) return;
    if (!testFinalPersistAndExit()) return;
}

bool Settings2SelfTest::testStartupAndOpen() {
    info(QStringLiteral("startup: collapsed=%1 visible=%2 popup=%3")
             .arg(m_qt->isCollapsed()).arg(m_qt->isVisible()).arg(m_bridge->popupOpen()));
    rec(settingsPath().endsWith(QStringLiteral("settings.ini")),
        QStringLiteral("配置路径为候选目录 settings.ini"),
        QStringLiteral("path=%1 bridge.settingsPath=%2")
            .arg(settingsPath(), m_bridge->settingsPath()));
    rec(m_bridge->settingsPath() == settingsPath(),
        QStringLiteral("桥 settingsPath 与真实配置文件一致"));
    rec(settingsBool(QStringLiteral("ui/manageAutostart"), true) == false,
        QStringLiteral("隔离保护：ui/manageAutostart=false，不写真实 HKCU Run"));
    rec(settingsString(QStringLiteral("ui/mode")) == QLatin1String("modern"),
        QStringLiteral("基线为 modern UI 模式"));
    rec(m_qt->isCollapsed() && !m_qt->isVisible(),
        QStringLiteral("默认启动保持贴边收起（ui/startCollapsed 默认 true）"),
        QStringLiteral("collapsed=%1 visible=%2").arg(m_qt->isCollapsed()).arg(m_qt->isVisible()));
    rec(m_bridge->startupCollapsed() && m_bridge->slideshowAuto()
            && m_bridge->defaultTool() == static_cast<int>(Tool::Pen)
            && m_bridge->darkMode(),
        QStringLiteral("默认镜像状态：startupCollapsed=true / slideshowAuto=true / defaultTool=Pen / dark"),
        QStringLiteral("startCollapsed=%1 slideshowAuto=%2 defaultTool=%3 dark=%4")
            .arg(m_bridge->startupCollapsed()).arg(m_bridge->slideshowAuto())
            .arg(m_bridge->defaultTool()).arg(m_bridge->darkMode()));
    rec(settingsString(QStringLiteral("ui/glass"), QStringLiteral("auto")) == QLatin1String("auto")
            && m_bridge->glassMode() == QLatin1String("auto"),
        QStringLiteral("默认玻璃模式 auto"),
        QStringLiteral("settings=%1 bridge=%2 backend=%3")
            .arg(settingsString(QStringLiteral("ui/glass")), m_bridge->glassMode(), m_bridge->glassBackend()));

    // 托盘“设置”从收起态自动展开并打开设置中心
    const bool opened = openSettingsViaTray();
    rec(opened && m_qt->isVisible() && !m_qt->isCollapsed(),
        QStringLiteral("托盘“设置”从收起态自动展开并打开设置中心"),
        QStringLiteral("popup=%1 visible=%2 collapsed=%3")
            .arg(m_bridge->popupOpen()).arg(m_qt->isVisible()).arg(m_qt->isCollapsed()));
    rec(m_qt->width() == 656 && m_qt->height() == 508,
        QStringLiteral("设置中心窗口尺寸保持 656x508"),
        QStringLiteral("%1x%2").arg(m_qt->width()).arg(m_qt->height()));
    gotoPage(0);
    rec(findText(QStringLiteral("常规偏好")) != nullptr,
        QStringLiteral("设置中心默认页为通用（常规偏好）"));
    rec(findText(QStringLiteral("通用")) && findText(QStringLiteral("外观"))
            && findText(QStringLiteral("批注")) && findText(QStringLiteral("手势"))
            && findText(QStringLiteral("快捷键")) && findText(QStringLiteral("关于")),
        QStringLiteral("六个设置导航项全部可见（通用/外观/批注/手势/快捷键/关于）"));
    rec(findText(QStringLiteral("LumaInk v1.3")) != nullptr
            && findText(QStringLiteral("UI-5 发行版")) == nullptr
            && findText(QStringLiteral("v1.2-m3")) == nullptr,
        QStringLiteral("版本条仅显示 LumaInk v1.3，无 UI-5 / 旧版本残留"));

    // 深色基线六页截图（实际候选进程渲染 + 中性复杂底合成）
    captureTour(QStringLiteral("dark"));
    gotoPage(0);
    return true;
}

bool Settings2SelfTest::testGeneralPage() {
    gotoPage(0);
    rec(findText(QStringLiteral("基础行为")) && findText(QStringLiteral("窗口行为"))
            && !findText(QStringLiteral("主题外观")),
        QStringLiteral("通用页保留基础行为/窗口行为卡片，主题外观归入外观页"));
    const QList<QQuickItem *> sw = findSwitches();
    rec(sw.size() == 1 && sw[0]->property("checked").toBool() == m_bridge->autostart(),
        QStringLiteral("通用页仅 1 个真实开关（开机自启）且状态与后端一致"),
        QStringLiteral("count=%1 checked=%2 bridge=%3")
            .arg(sw.size()).arg(sw.isEmpty() ? -1 : sw[0]->property("checked").toBool())
            .arg(m_bridge->autostart()));
    rec(countVisibleText(QStringLiteral("说明")) == 4,
        QStringLiteral("通用页保留 4 条只读“说明”徽标"),
        QStringLiteral("count=%1").arg(countVisibleText(QStringLiteral("说明"))));
    rec(countChoices() == 2, QStringLiteral("通用页有 2 个真实选择器（启动收起/放映联动）"),
        QStringLiteral("choices=%1").arg(countChoices()));
    QQuickItem *cStart = findByName(QStringLiteral("choiceStartupCollapsed"));
    QQuickItem *cSlide = findByName(QStringLiteral("choiceSlideshowAuto"));
    rec(cStart && cStart->property("currentIndex").toInt() == 0
            && cSlide && cSlide->property("currentIndex").toInt() == 0,
        QStringLiteral("选择器初始索引与默认值一致（收起 / 自动）"));

    // 启动时收起：收起 -> 展开
    const bool clickedStart = clickChoiceOption(QStringLiteral("choiceStartupCollapsed"),
                                                 QStringLiteral("展开"));
    rec(clickedStart && !m_bridge->startupCollapsed()
            && !settingsBool(QStringLiteral("ui/startCollapsed"), true)
            && cStart && cStart->property("currentIndex").toInt() == 1,
        QStringLiteral("点击“启动时收起=展开” → settings/bridge/QML 同步为 false"),
        QStringLiteral("settings=%1 bridge=%2 choice=%3")
            .arg(settingsBool(QStringLiteral("ui/startCollapsed"), true))
            .arg(m_bridge->startupCollapsed())
            .arg(cStart ? cStart->property("currentIndex").toInt() : -1));

    // 放映自动联动：自动 -> 不联动
    const bool clickedSlide = clickChoiceOption(QStringLiteral("choiceSlideshowAuto"),
                                                 QStringLiteral("不联动"));
    rec(clickedSlide && !m_bridge->slideshowAuto() && !m_w->m_slideshowAuto
            && !settingsBool(QStringLiteral("ui/slideshowAuto"), true)
            && cSlide && cSlide->property("currentIndex").toInt() == 1,
        QStringLiteral("点击“放映自动联动=不联动” → 写入 ui/slideshowAuto=false 并停用宿主自动联动"),
        QStringLiteral("settings=%1 bridge=%2 host=%3")
            .arg(settingsBool(QStringLiteral("ui/slideshowAuto"), true))
            .arg(m_bridge->slideshowAuto()).arg(m_w->m_slideshowAuto));

    // 开机自启：真实开关 + 托盘同步（manageAutostart=false 仅本地状态，不写注册表）
    QAction *actAuto = trayAction(QStringLiteral("开机自启"));
    rec(actAuto && actAuto->isCheckable() && !actAuto->isChecked() && !m_bridge->autostart()
            && !settingsBool(QStringLiteral("ui/autostart"), true),
        QStringLiteral("开机自启初始关闭（候选基线）且托盘勾选一致"));
    if (!sw.isEmpty()) {
        scrollToItem(sw[0]);
        const QList<QQuickItem *> swNow = findSwitches();
        if (!swNow.isEmpty()) clickQuickItem(swNow[0]);
        pump(240);
        QQuickItem *sw2 = findSwitches().value(0);
        QAction *actAuto2 = trayAction(QStringLiteral("开机自启"));
        rec(sw2 && sw2->property("checked").toBool()
                && m_bridge->autostart()
                && settingsBool(QStringLiteral("ui/autostart"), false)
                && actAuto2 && actAuto2->isChecked(),
            QStringLiteral("设置中心打开开机自启 → bridge/settings/托盘三处同步 true"),
            QStringLiteral("bridge=%1 settings=%2 tray=%3")
                .arg(m_bridge->autostart()).arg(settingsBool(QStringLiteral("ui/autostart"), false))
                .arg(actAuto2 ? actAuto2->isChecked() : -1));
    }
    rec(settingsBool(QStringLiteral("ui/manageAutostart"), true) == false,
        QStringLiteral("切换开机自启后 ui/manageAutostart 仍为 false（未触达真实注册表）"));
    rec(findText(QStringLiteral("退出方式")) && findText(QStringLiteral("窗口置顶"))
            && findText(QStringLiteral("贴边停靠")) && findText(QStringLiteral("放映贴边")),
        QStringLiteral("通用页只读行为说明齐备且不伪装为开关"));
    return true;
}

bool Settings2SelfTest::testAnnotationPage() {
    gotoPage(2);
    rec(findText(QStringLiteral("默认工具")) && findText(QStringLiteral("默认颜色与线宽"))
            && findText(QStringLiteral("笔刷行为")),
        QStringLiteral("批注页三张卡片：默认工具/默认颜色与线宽/笔刷行为"));
    QQuickItem *cTool = findByName(QStringLiteral("choiceDefaultTool"));
    rec(cTool && cTool->property("currentIndex").toInt() == 0,
        QStringLiteral("默认工具初始为画笔（index 0）"));

    const bool clickedTool = clickChoiceOption(QStringLiteral("choiceDefaultTool"),
                                                QStringLiteral("荧光笔"));
    rec(clickedTool && m_bridge->defaultTool() == 2
            && m_w->m_lastDrawTool == Tool::Highlighter
            && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == 2
            && cTool && cTool->property("currentIndex").toInt() == 1,
        QStringLiteral("选择默认工具=荧光笔 → settings/bridge/宿主 lastDrawTool 同步"),
        QStringLiteral("settings=%1 bridge=%2 host=%3 choice=%4")
            .arg(settingsValue(QStringLiteral("ui/defaultTool")).toInt())
            .arg(m_bridge->defaultTool()).arg(static_cast<int>(m_w->m_lastDrawTool))
            .arg(cTool ? cTool->property("currentIndex").toInt() : -1));

    // 行为：从鼠标切换批注，应使用默认工具荧光笔
    m_w->applyTool(Tool::Cursor);
    pump(120);
    m_w->onToggleAnnotation();
    pump(160);
    rec(m_overlay->tool() == Tool::Highlighter,
        QStringLiteral("宿主行为：默认工具=荧光笔 → 开启批注使用 Highlighter"),
        QStringLiteral("tool=%1").arg(toolName(static_cast<int>(m_overlay->tool()))));
    m_w->onToggleAnnotation();
    pump(140);
    const int beforeInvalid = m_bridge->defaultTool();
    m_bridge->requestDefaultTool(9);   // 非法值必须被宿主拒绝
    pump(140);
    rec(m_bridge->defaultTool() == beforeInvalid
            && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == beforeInvalid
            && static_cast<int>(m_w->m_lastDrawTool) == beforeInvalid,
        QStringLiteral("非法 defaultTool(9) 被宿主拒绝，不污染配置"),
        QStringLiteral("bridge=%1 settings=%2")
            .arg(m_bridge->defaultTool())
            .arg(settingsValue(QStringLiteral("ui/defaultTool")).toInt()));

    // 颜色：真实色块点击立即写 pen/color 并同步 Overlay / toolbar
    rec(findText(QStringLiteral("画笔平滑")) && findText(QStringLiteral("荧光笔"))
            && findText(QStringLiteral("多指触控")),
        QStringLiteral("批注页笔刷行为说明展示真实固定策略"));
    const bool clickedSwatch = clickSwatch(QStringLiteral("#FF9F0A"));
    rec(clickedSwatch && m_overlay->color().name() == QLatin1String("#ff9f0a")
            && QColor(m_bridge->currentColor()).name() == QLatin1String("#ff9f0a")
            && settingsString(QStringLiteral("pen/color")).toLower() == QLatin1String("#ff9f0a"),
        QStringLiteral("点击橙色色块 → Overlay/bridge/settings.ini 即时同步 #FF9F0A"),
        QStringLiteral("overlay=%1 bridge=%2 settings=%3")
            .arg(m_overlay->color().name(), QColor(m_bridge->currentColor()).name(),
                 settingsString(QStringLiteral("pen/color"))));

    // 线宽滑块：点击 50% 位置 -> 约 30.5px
    QQuickItem *slider = findByName(QStringLiteral("penWidthSlider"));
    rec(slider != nullptr, QStringLiteral("批注页线宽滑块可见"));
    if (slider) {
        scrollToItem(slider);
        slider = findByName(QStringLiteral("penWidthSlider"));
        const bool clickedSlider = clickQuickItemAt(
            slider, QPointF(9.0 + 0.50 * (slider->width() - 18.0), slider->height() / 2.0));
        pump(260);
        const qreal w = m_bridge->brushWidth();
        rec(clickedSlider && w > 25.0 && w < 36.0
                && qAbs(m_overlay->penWidth() - w) < 0.06
                && qAbs(settingsDouble(QStringLiteral("pen/width"), 0.0) - w) < 0.06
                && qAbs(slider->property("value").toReal() - w) < 0.06,
            QStringLiteral("拖动/点击线宽滑块 50% → Overlay/bridge/settings/QML 同步"),
            QStringLiteral("bridge=%1 overlay=%2 settings=%3")
                .arg(w, 0, 'f', 1).arg(m_overlay->penWidth(), 0, 'f', 1)
                .arg(settingsDouble(QStringLiteral("pen/width"), 0.0), 0, 'f', 1));
    }

    // 恢复默认笔触（真实按钮，两步？笔触重置为单步按钮）
    QQuickItem *resetPen = findByName(QStringLiteral("buttonResetPen"));
    rec(resetPen != nullptr, QStringLiteral("找到“恢复默认笔触”按钮"));
    const bool clickedReset = clickButton(QStringLiteral("buttonResetPen"));
    pump(220);
    QQuickItem *slider2 = findByName(QStringLiteral("penWidthSlider"));
    rec(clickedReset
            && m_overlay->color().name() == QLatin1String("#ff3b30")
            && QColor(m_bridge->currentColor()).name() == QLatin1String("#ff3b30")
            && settingsString(QStringLiteral("pen/color")).toLower() == QLatin1String("#ff3b30")
            && qAbs(m_overlay->penWidth() - 4.0) < 0.01
            && qAbs(m_bridge->brushWidth() - 4.0) < 0.01
            && qAbs(settingsDouble(QStringLiteral("pen/width"), 0.0) - 4.0) < 0.01
            && slider2 && qAbs(slider2->property("value").toReal() - 4.0) < 0.06
            && findText(QStringLiteral("4.0 px")) != nullptr,
        QStringLiteral("点击“恢复默认笔触” → 颜色 #FF3B30 / 线宽 4.0 / 控件回写"),
        QStringLiteral("color=%1 width=%2 slider=%3")
            .arg(m_overlay->color().name()).arg(m_overlay->penWidth(), 0, 'f', 1)
            .arg(slider2 ? slider2->property("value").toReal() : -1.0));

    // 为后续“恢复默认设置 / 持久化”重新设置为非默认值：橙色 + 约 30.5px
    const bool reSwatch = clickSwatch(QStringLiteral("#FF9F0A"));
    QQuickItem *slider3 = findByName(QStringLiteral("penWidthSlider"));
    bool reSlider = false;
    if (slider3) {
        scrollToItem(slider3);
        slider3 = findByName(QStringLiteral("penWidthSlider"));
        reSlider = clickQuickItemAt(
            slider3, QPointF(9.0 + 0.50 * (slider3->width() - 18.0), slider3->height() / 2.0));
        pump(260);
    }
    rec(reSwatch && reSlider && m_overlay->color().name() == QLatin1String("#ff9f0a")
            && m_overlay->penWidth() > 25.0 && m_overlay->penWidth() < 36.0,
        QStringLiteral("再次设置非默认笔触（橙色 + 约 30px）供持久化/重置验证"),
        QStringLiteral("color=%1 width=%2").arg(m_overlay->color().name())
            .arg(m_overlay->penWidth(), 0, 'f', 1));
    return true;
}

bool Settings2SelfTest::testAppearanceThemeAndTour() {
    gotoPage(1);
    rec(findText(QStringLiteral("主题外观")) && findText(QStringLiteral("玻璃效果"))
            && !findText(QStringLiteral("设计规范")) && !findText(QStringLiteral("设计概览")),
        QStringLiteral("外观页仅保留主题外观/玻璃效果卡片，已删除设计规范（设计概览）模块"));
    QQuickItem *swFollow = findByName(QStringLiteral("switchFollowSystemTheme"));
    QQuickItem *swTheme = findByName(QStringLiteral("switchTheme"));
    const QVariant followSetting = settingsValue(QStringLiteral("ui/followSystemTheme"));
    rec(swFollow && swTheme && swFollow->property("checked").toBool()
            && swTheme->property("checked").toBool() == m_bridge->darkMode()
            && m_bridge->followSystemTheme()
            && (!followSetting.isValid() || followSetting.toBool()),
        QStringLiteral("外观页 2 个真实开关：跟随系统默认开启且与后端一致，深浅主题状态一致"),
        QStringLiteral("follow=%1 followChecked=%2 dark=%3 themeChecked=%4 saved=%5")
            .arg(m_bridge->followSystemTheme())
            .arg(swFollow ? swFollow->property("checked").toBool() : -1)
            .arg(m_bridge->darkMode())
            .arg(swTheme ? swTheme->property("checked").toBool() : -1)
            .arg(followSetting.isValid() ? followSetting.toString() : QStringLiteral("<default>")));
    rec(countVisibleText(QStringLiteral("说明")) == 1,
        QStringLiteral("外观页仅保留 1 个“说明”徽标（玻璃状态），设计规范 3 条已移除"),
        QStringLiteral("count=%1").arg(countVisibleText(QStringLiteral("说明"))));
    rec(!findText(QStringLiteral("品牌强调色")) && !findText(QStringLiteral("图标描边"))
            && !findText(QStringLiteral("圆角体系")),
        QStringLiteral("设计规范行（品牌色/图标描边/圆角）已彻底移除"));
    const QString expectGlassDesc = m_bridge->liveBackdrop()
        ? QStringLiteral("实时 GPU 背景模糊") : QStringLiteral("自包含半透明玻璃材质，未启用系统实时背景模糊");
    QQuickItem *glassDescItem = findItem([&](QQuickItem *it) {
        return it->property("text").toString().startsWith(expectGlassDesc);
    });
    rec(glassDescItem != nullptr,
        QStringLiteral("玻璃状态文案如实反映当前实时/伪玻璃"),
        QStringLiteral("live=%1 backend=%2 desc=%3")
            .arg(m_bridge->liveBackdrop() ? 1 : 0).arg(m_bridge->glassBackend(), expectGlassDesc));
    QQuickItem *followTitle = findText(QStringLiteral("跟随系统"));
    rec(followTitle != nullptr && findText(QStringLiteral("未实现")) == nullptr,
        QStringLiteral("“跟随系统”为真实可用项，不再标注未实现"));

    // 玻璃模式真实切换：自动 -> 关闭 -> 自动
    QQuickItem *cGlass = findByName(QStringLiteral("choiceGlassMode"));
    rec(cGlass && cGlass->property("currentIndex").toInt() == 0,
        QStringLiteral("玻璃模式初始为自动（index 0）"));
    const bool clickedOff = clickChoiceOption(QStringLiteral("choiceGlassMode"),
                                               QStringLiteral("关闭"));
    pump(220);
    rec(clickedOff && settingsString(QStringLiteral("ui/glass")) == QLatin1String("off")
            && m_bridge->glassMode() == QLatin1String("off")
            && m_qt->glassMode() == QLatin1String("off")
            && !m_bridge->liveBackdrop()
            && m_bridge->glassBackend().startsWith(QStringLiteral("pseudo")),
        QStringLiteral("玻璃模式=关闭 → ui/glass=off，玻璃实时关闭并回退伪玻璃"),
        QStringLiteral("settings=%1 bridge=%2 toolbar=%3 live=%4 backend=%5")
            .arg(settingsString(QStringLiteral("ui/glass")), m_bridge->glassMode(), m_qt->glassMode())
            .arg(m_bridge->liveBackdrop() ? 1 : 0).arg(m_bridge->glassBackend()));
    const bool clickedAuto = clickChoiceOption(QStringLiteral("choiceGlassMode"),
                                                QStringLiteral("自动"));
    pump(360);
    rec(clickedAuto && settingsString(QStringLiteral("ui/glass")) == QLatin1String("auto")
            && m_bridge->glassMode() == QLatin1String("auto")
            && m_qt->glassMode() == QLatin1String("auto")
            && cGlass && cGlass->property("currentIndex").toInt() == 0,
        QStringLiteral("玻璃模式=自动 → ui/glass=auto，模式回写宿主与 QML"),
        QStringLiteral("settings=%1 bridge=%2 toolbar=%3 backend=%4 live=%5")
            .arg(settingsString(QStringLiteral("ui/glass")), m_bridge->glassMode(), m_qt->glassMode(),
                 m_bridge->glassBackend()).arg(m_bridge->liveBackdrop() ? 1 : 0));

    // 深浅主题：真实开关切换 + 即落盘 + 自动关闭跟随系统 + QML 主题显示
    QQuickItem *swThemeToggle = findByName(QStringLiteral("switchTheme"));
    rec(swThemeToggle != nullptr, QStringLiteral("找到外观页深浅主题开关"));
    if (swThemeToggle) {
        scrollToItem(swThemeToggle);
        swThemeToggle = findByName(QStringLiteral("switchTheme"));
        if (swThemeToggle) clickQuickItem(swThemeToggle);
        pump(320);
        QQuickItem *swFollowAfter = findByName(QStringLiteral("switchFollowSystemTheme"));
        rec(!m_bridge->darkMode() && settingsString(QStringLiteral("ui/theme")) == QLatin1String("light")
                && !m_bridge->followSystemTheme()
                && !settingsBool(QStringLiteral("ui/followSystemTheme"), true)
                && swFollowAfter && !swFollowAfter->property("checked").toBool()
                && findText(QStringLiteral("浅色主题")) != nullptr,
            QStringLiteral("设置中心切换主题开关 → 浅色即时生效/落盘，并关闭跟随系统"),
            QStringLiteral("dark=%1 settings=%2 follow=%3 followIni=%4 lightChip=%5")
                .arg(m_bridge->darkMode()).arg(settingsString(QStringLiteral("ui/theme")))
                .arg(m_bridge->followSystemTheme())
                .arg(settingsBool(QStringLiteral("ui/followSystemTheme"), true))
                .arg(findText(QStringLiteral("浅色主题")) ? 1 : 0));
    }
    // 浅色主题六页截图
    captureTour(QStringLiteral("light"));
    gotoPage(1);
    QQuickItem *swLight = findByName(QStringLiteral("switchTheme"));
    QQuickItem *swFollowLight = findByName(QStringLiteral("switchFollowSystemTheme"));
    rec(swLight && !swLight->property("checked").toBool()
            && swFollowLight && !swFollowLight->property("checked").toBool(),
        QStringLiteral("浅色主题下外观页主题开关未勾选、跟随系统已关闭"));
    // 保持浅色进入后续“恢复默认设置”验证
    return true;
}

bool Settings2SelfTest::testGestureAndShortcuts() {
    gotoPage(3);
    rec(findText(QStringLiteral("触控书写")) && findText(QStringLiteral("防误触"))
            && findText(QStringLiteral("多指手势")) && findText(QStringLiteral("边缘保护")),
        QStringLiteral("手势页保留触控书写/多指手势/防误触/边缘保护"));
    rec(findSwitches().isEmpty() && countChoices() == 0
            && countVisibleText(QStringLiteral("说明")) == 4,
        QStringLiteral("手势页无开关/无虚假选择器，4 行均为只读说明"),
        QStringLiteral("switches=%1 choices=%2 notes=%3")
            .arg(findSwitches().size()).arg(countChoices())
            .arg(countVisibleText(QStringLiteral("说明"))));
    gotoPage(4);
    rec(findText(QStringLiteral("批注与编辑")) && findText(QStringLiteral("放映辅助")),
        QStringLiteral("快捷键页展示批注编辑与放映辅助两组"));
    rec(findText(QStringLiteral("Ctrl+Alt+D（系统全局热键）")) != nullptr
            && findText(QStringLiteral("Esc（批注层获得焦点时）")) != nullptr
            && findText(QStringLiteral("PageDown / → / 空格")) != nullptr
            && findText(QStringLiteral("PageUp / ←")) != nullptr,
        QStringLiteral("快捷键页如实列出已实现映射（全局热键/Esc/翻页）"));
    rec(findText(QStringLiteral("自定义与冲突检测")) != nullptr
            && findText(QStringLiteral("未实现")) != nullptr
            && findSwitches().isEmpty() && countChoices() == 0,
        QStringLiteral("快捷键页无虚假配置控件，自定义与冲突检测如实标注未实现"),
        QStringLiteral("switches=%1 choices=%2"))
    ;
    return true;
}

bool Settings2SelfTest::testAboutResetAndDiagnostics() {
    gotoPage(5);
    rec(findText(QStringLiteral("版本信息")) && findText(QStringLiteral("开源许可"))
            && findText(QStringLiteral("维护与诊断"))
            && findText(QStringLiteral("LumaInk v1.3")) != nullptr,
        QStringLiteral("关于页包含版本信息(LumaInk v1.3)/开源许可/维护与诊断"));
    rec(findSwitches().size() == 1 && findByName(QStringLiteral("switchAutoCheckUpdate"))
            && findText(QStringLiteral("自动检查更新"))
            && countVisibleText(QStringLiteral("说明")) == 3
            && !findText(QStringLiteral("构建类型"))
            && !findText(QStringLiteral("UI-5 发行版")),
        QStringLiteral("关于页保留 3 个只读“说明”徽标+自动检查更新真实开关，旧构建类型已删"),
        QStringLiteral("switches=%1 notes=%2")
            .arg(findSwitches().size()).arg(countVisibleText(QStringLiteral("说明"))));
    QQuickItem *swUpdate = findByName(QStringLiteral("switchAutoCheckUpdate"));
    rec(swUpdate && swUpdate->property("checked").toBool() == m_bridge->autoCheckUpdate()
            && m_bridge->autoCheckUpdate(),
        QStringLiteral("“自动检查更新”默认开启且开关状态与桥一致"));
    // 自动检查更新：关闭 -> 写 settings.ini；重新开启 -> 自测模式不联网，状态如实显示
    const bool updOffClick = clickButton(QStringLiteral("switchAutoCheckUpdate"));
    pump(220);
    rec(updOffClick && !m_bridge->autoCheckUpdate()
            && !settingsBool(QStringLiteral("ui/autoCheckUpdate"), true)
            && m_bridge->updateStatus() == QStringLiteral("已关闭自动检查"),
        QStringLiteral("关闭“自动检查更新” → 写 ui/autoCheckUpdate=false 并显示已关闭"),
        QStringLiteral("bridge=%1 ini=%2 status=%3")
            .arg(m_bridge->autoCheckUpdate())
            .arg(settingsBool(QStringLiteral("ui/autoCheckUpdate"), true))
            .arg(m_bridge->updateStatus()));
    const bool updOnClick = clickButton(QStringLiteral("switchAutoCheckUpdate"));
    pump(220);
    rec(updOnClick && m_bridge->autoCheckUpdate()
            && settingsBool(QStringLiteral("ui/autoCheckUpdate"), false)
            && m_bridge->updateStatus() == QStringLiteral("尚未检查"),
        QStringLiteral("重新开启“自动检查更新” → 写 ui/autoCheckUpdate=true，自测模式不联网"),
        QStringLiteral("bridge=%1 ini=%2 status=%3")
            .arg(m_bridge->autoCheckUpdate())
            .arg(settingsBool(QStringLiteral("ui/autoCheckUpdate"), false))
            .arg(m_bridge->updateStatus()));
    // 为验证重置确实复位自动检查更新，先把它关掉
    clickButton(QStringLiteral("switchAutoCheckUpdate"));
    pump(180);
    QQuickItem *diagPath = findByName(QStringLiteral("diagSettingsPath"));
    QQuickItem *diagBackend = findByName(QStringLiteral("diagBackend"));
    QQuickItem *diagEngine = findByName(QStringLiteral("diagEngine"));
    rec(diagPath && diagPath->property("text").toString().contains(settingsPath()),
        QStringLiteral("诊断项显示真实 settings.ini 路径"),
        QStringLiteral("text=%1").arg(diagPath ? diagPath->property("text").toString() : QString()));
    rec(diagBackend && diagBackend->property("text").toString().contains(m_bridge->glassMode())
            && diagBackend->property("text").toString().contains(m_bridge->glassBackend()),
        QStringLiteral("诊断项显示真实玻璃模式/后端"),
        QStringLiteral("text=%1").arg(diagBackend ? diagBackend->property("text").toString() : QString()));
    rec(diagEngine && diagEngine->property("text").toString().contains(m_bridge->qtVersion())
            && diagEngine->property("text").toString().contains(QStringLiteral("浅色")),
        QStringLiteral("诊断项显示真实 Qt 版本与当前主题"),
        QStringLiteral("text=%1").arg(diagEngine ? diagEngine->property("text").toString() : QString()));

    // 恢复默认设置：两步确认（先取消，不改状态）
    const bool clickedReset = clickButton(QStringLiteral("buttonResetSettings"));
    QQuickItem *confirm = findByName(QStringLiteral("buttonConfirmReset"));
    QQuickItem *cancel = findByName(QStringLiteral("buttonCancelReset"));
    rec(clickedReset && confirm && cancel && effVisible(confirm) && effVisible(cancel)
            && !m_bridge->darkMode(),
        QStringLiteral("点击“恢复默认设置”出现确认/取消，尚未修改当前设置"));
    if (cancel) clickQuickItem(cancel);
    pump(200);
    rec(!m_bridge->darkMode() && settingsString(QStringLiteral("ui/theme")) == QLatin1String("light")
            && m_bridge->defaultTool() == 2 && !settingsBool(QStringLiteral("ui/startCollapsed"), true)
            && !m_bridge->autoCheckUpdate()
            && findByName(QStringLiteral("buttonConfirmReset"))
            && !effVisible(findByName(QStringLiteral("buttonConfirmReset"))),
        QStringLiteral("点击“取消”不修改任何设置且隐藏确认按钮"));
    // 确认重置
    clickButton(QStringLiteral("buttonResetSettings"));
    const bool confirmed = clickButton(QStringLiteral("buttonConfirmReset"));
    pump(360);
    rec(confirmed
            && m_bridge->darkMode() && settingsString(QStringLiteral("ui/theme")) == QLatin1String("dark")
            && m_bridge->followSystemTheme()
            && settingsBool(QStringLiteral("ui/followSystemTheme"), false)
            && settingsString(QStringLiteral("ui/glass")) == QLatin1String("auto")
            && m_bridge->glassMode() == QLatin1String("auto")
            && m_bridge->startupCollapsed() && settingsBool(QStringLiteral("ui/startCollapsed"), false)
            && m_bridge->slideshowAuto() && settingsBool(QStringLiteral("ui/slideshowAuto"), false)
            && m_w->m_slideshowAuto
            && m_bridge->defaultTool() == 1 && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == 1
            && static_cast<int>(m_w->m_lastDrawTool) == 1
            && settingsValue(QStringLiteral("ui/lastTool")).toInt() == 1
            && m_bridge->autoCheckUpdate() && settingsBool(QStringLiteral("ui/autoCheckUpdate"), false)
            && m_bridge->updateStatus() == QStringLiteral("尚未检查"),
        QStringLiteral("确认恢复默认设置 → 主题深色/玻璃自动/启动收起/放映联动/默认工具画笔/自动检查更新全部复位"),
        QStringLiteral("dark=%1 glass=%2 start=%3 slide=%4 tool=%5 last=%6 upd=%7")
            .arg(m_bridge->darkMode()).arg(m_bridge->glassMode())
            .arg(m_bridge->startupCollapsed()).arg(m_bridge->slideshowAuto())
            .arg(m_bridge->defaultTool())
            .arg(settingsValue(QStringLiteral("ui/lastTool")).toInt())
            .arg(m_bridge->autoCheckUpdate()));
    rec(m_overlay->color().name() == QLatin1String("#ff3b30")
            && qAbs(m_overlay->penWidth() - 4.0) < 0.01
            && QColor(m_bridge->currentColor()).name() == QLatin1String("#ff3b30")
            && qAbs(m_bridge->brushWidth() - 4.0) < 0.01
            && settingsString(QStringLiteral("pen/color")).toLower() == QLatin1String("#ff3b30")
            && qAbs(settingsDouble(QStringLiteral("pen/width"), 0.0) - 4.0) < 0.01,
        QStringLiteral("恢复默认设置同时复位笔色 #FF3B30 / 线宽 4.0（Overlay/bridge/settings）"),
        QStringLiteral("overlay=%1/%2 bridge=%3/%4")
            .arg(m_overlay->color().name()).arg(m_overlay->penWidth(), 0, 'f', 1)
            .arg(QColor(m_bridge->currentColor()).name()).arg(m_bridge->brushWidth(), 0, 'f', 1));
    rec(settingsBool(QStringLiteral("ui/autostart"), false) && m_bridge->autostart()
            && settingsBool(QStringLiteral("ui/manageAutostart"), true) == false
            && settingsString(QStringLiteral("ui/mode")) == QLatin1String("modern")
            && settingsBool(QStringLiteral("eula/accepted"), false),
        QStringLiteral("恢复默认设置不触碰 autostart/manageAutostart/mode/eula"),
        QStringLiteral("autostart=%1 manage=%2 mode=%3 eula=%4")
            .arg(settingsBool(QStringLiteral("ui/autostart"), false))
            .arg(settingsBool(QStringLiteral("ui/manageAutostart"), true))
            .arg(settingsString(QStringLiteral("ui/mode")))
            .arg(settingsBool(QStringLiteral("eula/accepted"), false)));
    rec(findText(QStringLiteral("已恢复默认设置（自启与界面模式保持不变）")) != nullptr,
        QStringLiteral("重置完成后页面给出真实反馈文案"));
    QAction *actAuto = trayAction(QStringLiteral("开机自启"));
    rec(actAuto && actAuto->isChecked() && m_bridge->autostart(),
        QStringLiteral("重置后开机自启状态（true）与托盘勾选保持同步"));
    // 重置后深色状态截图（诊断/页面可读性）
    gotoPage(0);
    capture(QStringLiteral("settings2_after_reset_general.png"));
    return true;
}

bool Settings2SelfTest::testSlideshowAutoBehavior() {
    // 重置后 slideshowAuto=true：真实 PowerPoint 模拟窗口应自动进入/退出放映
    closePopup();
    if (m_qt->isCollapsed() || !m_qt->isVisible()) {
        m_qt->expand();
        pump(650);
    }
    DummySlideshowWindow *d1 = new DummySlideshowWindow;
    d1->show();
    pump(200);
    const bool autoEntered = waitUntil([this] { return m_w->m_slideshow && m_bridge->slideshow(); },
                                       4200, 80);
    rec(autoEntered, QStringLiteral("slideshowAuto=true：模拟放映窗口 → 自动进入放映模式"));
    d1->hide();
    const bool autoExited = waitUntil([this] { return !m_w->m_slideshow; }, 4500, 80);
    pump(650);
    rec(autoExited && !m_bridge->slideshow(),
        QStringLiteral("slideshowAuto=true：放映窗口关闭 → 自动退出放映模式"));
    d1->deleteLater();
    pump(200);

    // 通过设置中心关闭自动联动
    rec(openSettingsViaTray(), QStringLiteral("重新打开设置中心（放映联动测试）"));
    gotoPage(0);
    const bool setOff = clickChoiceOption(QStringLiteral("choiceSlideshowAuto"),
                                           QStringLiteral("不联动"));
    rec(setOff && !m_w->m_slideshowAuto
            && !settingsBool(QStringLiteral("ui/slideshowAuto"), true),
        QStringLiteral("设置中心关闭放映自动联动并持久化"));
    closePopup();
    if (m_qt->isCollapsed() || !m_qt->isVisible()) {
        m_qt->expand();
        pump(650);
    }
    DummySlideshowWindow *d2 = new DummySlideshowWindow;
    d2->show();
    pump(260);
    pump(1700);   // 覆盖 3+ 个 500ms 轮询周期
    rec(!m_w->m_slideshow && !m_bridge->slideshow(),
        QStringLiteral("slideshowAuto=false：模拟放映窗口持续可见 1.7s 也不自动进入放映"),
        QStringLiteral("host=%1 bridge=%2").arg(m_w->m_slideshow).arg(m_bridge->slideshow()));
    d2->hide();
    pump(260);
    d2->deleteLater();
    pump(200);
    return true;
}

bool Settings2SelfTest::testFinalPersistAndExit() {
    // 重新打开设置中心，配置持久化/重启恢复用的非默认组合：
    // theme=light, glass=off, startCollapsed=false, slideshowAuto=false,
    // defaultTool=Highlighter(2), pen=#FF9F0A, width≈30.5, autostart=true (已为 true)
    if (m_bridge->popupOpen() != QLatin1String("settings")) {
        rec(openSettingsViaTray(), QStringLiteral("打开设置中心配置持久化组合"));
    }
    gotoPage(0);
    const bool startExpanded = clickChoiceOption(QStringLiteral("choiceStartupCollapsed"),
                                                  QStringLiteral("展开"));
    QQuickItem *cSlide = findByName(QStringLiteral("choiceSlideshowAuto"));
    rec(startExpanded && cSlide && cSlide->property("currentIndex").toInt() == 1
            && !settingsBool(QStringLiteral("ui/startCollapsed"), true)
            && !settingsBool(QStringLiteral("ui/slideshowAuto"), true),
        QStringLiteral("持久化组合：startCollapsed=false / slideshowAuto=false"),
        QStringLiteral("start=%1 slide=%2")
            .arg(settingsBool(QStringLiteral("ui/startCollapsed"), true))
            .arg(settingsBool(QStringLiteral("ui/slideshowAuto"), true)));
    QAction *actAuto = trayAction(QStringLiteral("开机自启"));
    rec(actAuto && actAuto->isChecked() && settingsBool(QStringLiteral("ui/autostart"), false),
        QStringLiteral("持久化组合：autostart 保持 true（重置未破坏）"));
    // 确保主题开关在界面上仍为打开（重置后保持）
    gotoPage(1);
    QQuickItem *swThemePersist = findByName(QStringLiteral("switchTheme"));
    if (swThemePersist && swThemePersist->property("checked").toBool()) {
        scrollToItem(swThemePersist);
        swThemePersist = findByName(QStringLiteral("switchTheme"));
        if (swThemePersist) clickQuickItem(swThemePersist);
        pump(320);
    }
    rec(m_bridge->darkMode() == false && settingsString(QStringLiteral("ui/theme")) == QLatin1String("light")
            && !m_bridge->followSystemTheme()
            && !settingsBool(QStringLiteral("ui/followSystemTheme"), true),
        QStringLiteral("持久化组合：theme=light / followSystemTheme=false"));
    const bool off = clickChoiceOption(QStringLiteral("choiceGlassMode"), QStringLiteral("关闭"));
    pump(240);
    rec(off && settingsString(QStringLiteral("ui/glass")) == QLatin1String("off")
            && m_bridge->glassMode() == QLatin1String("off")
            && !m_bridge->liveBackdrop(),
        QStringLiteral("持久化组合：glass=off 且玻璃实时已关闭"),
        QStringLiteral("settings=%1 bridge=%2 backend=%3 live=%4")
            .arg(settingsString(QStringLiteral("ui/glass")), m_bridge->glassMode(),
                 m_bridge->glassBackend()).arg(m_bridge->liveBackdrop() ? 1 : 0));
    gotoPage(2);
    const bool tool = clickChoiceOption(QStringLiteral("choiceDefaultTool"),
                                         QStringLiteral("荧光笔"));
    const bool color = clickSwatch(QStringLiteral("#FF9F0A"));
    QQuickItem *slider = findByName(QStringLiteral("penWidthSlider"));
    bool widthOk = false;
    if (slider) {
        scrollToItem(slider);
        slider = findByName(QStringLiteral("penWidthSlider"));
        clickQuickItemAt(slider, QPointF(9.0 + 0.5 * (slider->width() - 18.0), slider->height() / 2.0));
        pump(260);
        widthOk = m_bridge->brushWidth() > 25.0 && m_bridge->brushWidth() < 36.0;
    }
    const qreal finalWidth = m_overlay->penWidth();
    rec(tool && color && widthOk
            && m_bridge->defaultTool() == 2
            && m_overlay->color().name() == QLatin1String("#ff9f0a")
            && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == 2
            && settingsString(QStringLiteral("pen/color")).toLower() == QLatin1String("#ff9f0a"),
        QStringLiteral("持久化组合：defaultTool=Highlighter / pen=#FF9F0A / 线宽≈30px 已写入"),
        QStringLiteral("tool=%1 color=%2 width=%3")
            .arg(m_bridge->defaultTool()).arg(m_overlay->color().name()).arg(finalWidth, 0, 'f', 1));

    // 从批注页关闭再重开：应回到默认通用页（navIndex 重置）
    gotoPage(2);
    closePopup();
    if (openSettingsViaTray()) {
        pump(260);
        QQuickItem *p0 = findByName(QStringLiteral("settingsNavItem0"));
        const QQuickItem *active = findText(QStringLiteral("常规偏好"));
        QQuickItem *generalCard = findText(QStringLiteral("基础行为"));
        rec(active != nullptr && p0 != nullptr && generalCard != nullptr
                && findByName(QStringLiteral("choiceDefaultTool")) == nullptr,
            QStringLiteral("重新打开设置中心回到默认通用页（非上次批注页）"));
    } else {
        rec(false, QStringLiteral("重新打开设置中心失败"));
    }
    closePopup();
    pump(200);

    m_expectedColor = m_overlay->color();
    m_expectedWidth = m_overlay->penWidth();
    m_expectedDefaultTool = 2;
    m_expectedExit = true;

    // 捕获退出前最终组合截图（浅色/非默认状态）
    if (!m_bridge->popupOpen().isEmpty()) closePopup();
    // 简单记录当前宿主状态
    info(QStringLiteral("pre-exit: dark=%1 glass=%2 startCollapsed=%3 slideshowAuto=%4 defaultTool=%5 color=%6 width=%7")
             .arg(m_bridge->darkMode()).arg(m_bridge->glassMode())
             .arg(settingsBool(QStringLiteral("ui/startCollapsed"), true))
             .arg(settingsBool(QStringLiteral("ui/slideshowAuto"), true))
             .arg(settingsValue(QStringLiteral("ui/defaultTool")).toInt())
             .arg(m_overlay->color().name()).arg(m_overlay->penWidth(), 0, 'f', 1));

    QAction *actQuit = trayAction(QStringLiteral("退出 LumaInk"));
    rec(actQuit != nullptr, QStringLiteral("找到托盘“退出 LumaInk”"));
    if (!actQuit) return false;
    m_exitRequestedByTest = true;
    m_running = false;
    actQuit->trigger();   // onQuit 保存 pen/color / pen/width / ui/lastTool 并 qApp->quit()
    return true;
}


void Settings2SelfTest::runResumeFlow() {
    if (!testResumeLoadedState()) return;
    if (!testResumeInteractionsAndExit()) return;
}

bool Settings2SelfTest::testResumeLoadedState() {
    pump(900);
    // 1) 启动展开（ui/startCollapsed=false）
    rec(m_qt->isVisible() && !m_qt->isCollapsed(),
        QStringLiteral("重启恢复：ui/startCollapsed=false → 启动直接展开工具栏"),
        QStringLiteral("visible=%1 collapsed=%2").arg(m_qt->isVisible()).arg(m_qt->isCollapsed()));
    rec(m_bridge->startupCollapsed() == false
            && m_bridge->slideshowAuto() == false
            && m_w->m_slideshowAuto == false,
        QStringLiteral("重启恢复：bridge/host 反映 startCollapsed=false / slideshowAuto=false"),
        QStringLiteral("startCollapsed=%1 bridge.slideshowAuto=%2 host=%3")
            .arg(m_bridge->startupCollapsed()).arg(m_bridge->slideshowAuto()).arg(m_w->m_slideshowAuto));
    // 2) 主题浅色 + 玻璃关闭
    rec(m_bridge->darkMode() == false
            && settingsString(QStringLiteral("ui/theme")) == QLatin1String("light")
            && !m_bridge->followSystemTheme()
            && !settingsBool(QStringLiteral("ui/followSystemTheme"), true),
        QStringLiteral("重启恢复：浅色主题（ui/theme=light，followSystemTheme=false）"),
        QStringLiteral("dark=%1 settings=%2 follow=%3").arg(m_bridge->darkMode())
            .arg(settingsString(QStringLiteral("ui/theme")))
            .arg(m_bridge->followSystemTheme()));
    rec(m_bridge->glassMode() == QLatin1String("off") && m_qt->glassMode() == QLatin1String("off")
            && !m_bridge->liveBackdrop()
            && m_bridge->glassBackend().startsWith(QStringLiteral("pseudo"))
            && settingsString(QStringLiteral("ui/glass")) == QLatin1String("off"),
        QStringLiteral("重启恢复：玻璃模式 off（不启动实时玻璃）"),
        QStringLiteral("settings=%1 bridge=%2 toolbar=%3 backend=%4")
            .arg(settingsString(QStringLiteral("ui/glass")), m_bridge->glassMode(), m_qt->glassMode(),
                 m_bridge->glassBackend()));
    // 3) 默认工具优先于 lastTool
    rec(m_bridge->defaultTool() == 2 && m_w->m_lastDrawTool == Tool::Highlighter
            && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == 2,
        QStringLiteral("重启恢复：ui/defaultTool=2 优先于 ui/lastTool 决定默认工具"),
        QStringLiteral("bridge=%1 host=%2 lastTool=%3")
            .arg(m_bridge->defaultTool()).arg(static_cast<int>(m_w->m_lastDrawTool))
            .arg(settingsValue(QStringLiteral("ui/lastTool")).toInt()));
    m_w->applyTool(Tool::Cursor);
    pump(120);
    m_w->onToggleAnnotation();
    pump(180);
    rec(m_overlay->tool() == Tool::Highlighter,
        QStringLiteral("重启恢复：实际开启批注使用荧光笔（Highlighter）"),
        QStringLiteral("tool=%1").arg(toolName(static_cast<int>(m_overlay->tool()))));
    m_w->onToggleAnnotation();
    pump(140);
    // 4) 笔触
    rec(QColor(m_bridge->currentColor()).name() == QLatin1String("#ff9f0a")
            && m_overlay->color().name() == QLatin1String("#ff9f0a"),
        QStringLiteral("重启恢复：笔色 #FF9F0A"),
        QStringLiteral("bridge=%1 overlay=%2")
            .arg(QColor(m_bridge->currentColor()).name(), m_overlay->color().name()));
    const qreal expWidth = settingsDouble(QStringLiteral("pen/width"), -1.0);
    rec(expWidth > 25.0 && expWidth < 36.0
            && qAbs(m_bridge->brushWidth() - expWidth) < 0.06
            && qAbs(m_overlay->penWidth() - expWidth) < 0.06,
        QStringLiteral("重启恢复：线宽与 settings 保存值一致"),
        QStringLiteral("settings=%1 bridge=%2 overlay=%3")
            .arg(expWidth, 0, 'f', 1).arg(m_bridge->brushWidth(), 0, 'f', 1)
            .arg(m_overlay->penWidth(), 0, 'f', 1));
    // 5) 自启与保护
    QAction *actAuto = trayAction(QStringLiteral("开机自启"));
    rec(m_bridge->autostart() && settingsBool(QStringLiteral("ui/autostart"), false)
            && actAuto && actAuto->isChecked()
            && settingsBool(QStringLiteral("ui/manageAutostart"), true) == false,
        QStringLiteral("重启恢复：autostart=true 且 manageAutostart=false 隔离保护仍在"),
        QStringLiteral("bridge=%1 settings=%2 tray=%3 manage=%4")
            .arg(m_bridge->autostart()).arg(settingsBool(QStringLiteral("ui/autostart"), false))
            .arg(actAuto ? actAuto->isChecked() : -1)
            .arg(settingsBool(QStringLiteral("ui/manageAutostart"), true)));

    // 打开设置中心，核对各控件恢复值与持久化一致
    rec(openSettingsViaTray(), QStringLiteral("重启后打开设置中心"));
    gotoPage(0);
    QQuickItem *cStart = findByName(QStringLiteral("choiceStartupCollapsed"));
    QQuickItem *cSlide = findByName(QStringLiteral("choiceSlideshowAuto"));
    rec(cStart && cStart->property("currentIndex").toInt() == 1
            && cSlide && cSlide->property("currentIndex").toInt() == 1,
        QStringLiteral("重启恢复：通用页选择器显示 展开/不联动"),
        QStringLiteral("startChoice=%1 slideChoice=%2")
            .arg(cStart ? cStart->property("currentIndex").toInt() : -1)
            .arg(cSlide ? cSlide->property("currentIndex").toInt() : -1));
    const QList<QQuickItem *> genSw = findSwitches();
    rec(genSw.size() == 1 && genSw[0]->property("checked").toBool()
            && findText(QStringLiteral("浅色主题")) != nullptr,
        QStringLiteral("重启恢复：通用页自启开关勾选、主题徽标为浅色"),
        QStringLiteral("switches=%1 checked=%2 lightChip=%3")
            .arg(genSw.size()).arg(genSw.isEmpty() ? -1 : genSw[0]->property("checked").toBool())
            .arg(findText(QStringLiteral("浅色主题")) ? 1 : 0));
    gotoPage(1);
    QQuickItem *lookFollow = findByName(QStringLiteral("switchFollowSystemTheme"));
    QQuickItem *lookTheme = findByName(QStringLiteral("switchTheme"));
    QQuickItem *cGlass = findByName(QStringLiteral("choiceGlassMode"));
    rec(lookFollow && !lookFollow->property("checked").toBool()
            && lookTheme && !lookTheme->property("checked").toBool()
            && cGlass && cGlass->property("currentIndex").toInt() == 2,
        QStringLiteral("重启恢复：跟随系统/深浅主题开关均未勾选、玻璃模式显示关闭"),
        QStringLiteral("followChecked=%1 themeChecked=%2 glassChoice=%3")
            .arg(lookFollow ? lookFollow->property("checked").toBool() : -1)
            .arg(lookTheme ? lookTheme->property("checked").toBool() : -1)
            .arg(cGlass ? cGlass->property("currentIndex").toInt() : -1));
    QQuickItem *glassDesc = findItem([](QQuickItem *it) {
        return it->property("text").toString().contains(QStringLiteral("自包含半透明玻璃材质"));
    });
    rec(glassDesc != nullptr, QStringLiteral("重启恢复：外观页玻璃状态文案为伪玻璃（off）"));
    gotoPage(2);
    QQuickItem *cTool = findByName(QStringLiteral("choiceDefaultTool"));
    QQuickItem *swatch = findByName(QStringLiteral("penSwatchFF9F0A"));
    QQuickItem *slider = findByName(QStringLiteral("penWidthSlider"));
    rec(cTool && cTool->property("currentIndex").toInt() == 1
            && swatch && swatch->property("selected").toBool()
            && slider && qAbs(slider->property("value").toReal() - expWidth) < 0.06
            && findText(QString::number(expWidth, 'f', 1) + QStringLiteral(" px")) != nullptr,
        QStringLiteral("重启恢复：批注页工具/色块/线宽滑块与退出前一致"),
        QStringLiteral("toolChoice=%1 swatchSel=%2 slider=%3 (exp %4)")
            .arg(cTool ? cTool->property("currentIndex").toInt() : -1)
            .arg(swatch ? swatch->property("selected").toBool() : false)
            .arg(slider ? slider->property("value").toReal() : -1.0, 0, 'f', 1)
            .arg(expWidth, 0, 'f', 1));
    gotoPage(5);
    QQuickItem *diag = findByName(QStringLiteral("diagBackend"));
    rec(diag && diag->property("text").toString().contains(QStringLiteral("off"))
            && diag->property("text").toString().contains(QStringLiteral("伪玻璃")),
        QStringLiteral("重启恢复：关于页诊断反映 off/伪玻璃"),
        QStringLiteral("text=%1").arg(diag ? diag->property("text").toString() : QString()));
    capture(QStringLiteral("settings2_resume_light_about.png"));
    gotoPage(2);
    capture(QStringLiteral("settings2_resume_light_annotation.png"));
    return true;
}

bool Settings2SelfTest::testResumeInteractionsAndExit() {
    // 重启后恢复默认笔触按钮仍工作
    gotoPage(2);
    const bool clicked = clickButton(QStringLiteral("buttonResetPen"));
    pump(240);
    QQuickItem *slider = findByName(QStringLiteral("penWidthSlider"));
    rec(clicked && m_overlay->color().name() == QLatin1String("#ff3b30")
            && QColor(m_bridge->currentColor()).name() == QLatin1String("#ff3b30")
            && qAbs(m_overlay->penWidth() - 4.0) < 0.01
            && qAbs(m_bridge->brushWidth() - 4.0) < 0.01
            && slider && qAbs(slider->property("value").toReal() - 4.0) < 0.06
            && settingsString(QStringLiteral("pen/color")).toLower() == QLatin1String("#ff3b30"),
        QStringLiteral("重启后“恢复默认笔触”仍生效（#FF3B30 / 4.0px）"),
        QStringLiteral("color=%1 width=%2")
            .arg(m_overlay->color().name()).arg(m_overlay->penWidth(), 0, 'f', 1));
    // 重启后主题切换仍工作：浅色 -> 深色（不落盘恢复默认在退出后校验）
    gotoPage(1);
    QQuickItem *swResumeTheme = findByName(QStringLiteral("switchTheme"));
    if (swResumeTheme) {
        scrollToItem(swResumeTheme);
        swResumeTheme = findByName(QStringLiteral("switchTheme"));
        if (swResumeTheme) clickQuickItem(swResumeTheme);
        pump(320);
    }
    rec(m_bridge->darkMode() && settingsString(QStringLiteral("ui/theme")) == QLatin1String("dark"),
        QStringLiteral("重启后设置中心主题开关仍可切回深色并持久化"));
    // 保留 startCollapsed=false / slideshowAuto=false / defaultTool=2 / glass=off / autostart=true
    rec(!settingsBool(QStringLiteral("ui/startCollapsed"), true)
            && !settingsBool(QStringLiteral("ui/slideshowAuto"), true)
            && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == 2
            && settingsString(QStringLiteral("ui/glass")) == QLatin1String("off")
            && settingsBool(QStringLiteral("ui/autostart"), false),
        QStringLiteral("重启后恢复默认笔触/切主题不影响其余持久化项"));
    closePopup();
    m_expectedColor = QColor("#FF3B30");
    m_expectedWidth = 4.0;
    m_expectedDefaultTool = 2;
    m_resetPerformedInResume = true;
    m_expectedExit = true;

    QAction *actQuit = trayAction(QStringLiteral("退出 LumaInk"));
    rec(actQuit != nullptr, QStringLiteral("重启后找到托盘“退出 LumaInk”"));
    if (!actQuit) return false;
    m_exitRequestedByTest = true;
    m_running = false;
    actQuit->trigger();
    return true;
}

bool Settings2SelfTest::finishAfterExec(int exitCode) {
    if (m_finished) return m_fail == 0 && m_abortReason.isEmpty();
    m_finished = true;
    rec(m_exitRequestedByTest, QStringLiteral("由测试流程触发退出动作"),
        QStringLiteral("exitRequested=%1 exitCode=%2").arg(m_exitRequestedByTest).arg(exitCode));
    rec(exitCode == 0, QStringLiteral("候选进程正常退出（exit code 0）"),
        QStringLiteral("exitCode=%1").arg(exitCode));

    if (!m_resume) {
        rec(settingsString(QStringLiteral("ui/theme")) == QLatin1String("light")
                && settingsString(QStringLiteral("ui/glass")) == QLatin1String("off")
                && !settingsBool(QStringLiteral("ui/startCollapsed"), true)
                && !settingsBool(QStringLiteral("ui/slideshowAuto"), true)
                && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == 2
                && settingsValue(QStringLiteral("ui/lastTool")).toInt() == 2,
            QStringLiteral("退出后校验：全量非默认配置已落盘"),
            QStringLiteral("theme=%1 glass=%2 start=%3 slide=%4 default=%5 last=%6")
                .arg(settingsString(QStringLiteral("ui/theme")),
                     settingsString(QStringLiteral("ui/glass")))
                .arg(settingsBool(QStringLiteral("ui/startCollapsed"), true))
                .arg(settingsBool(QStringLiteral("ui/slideshowAuto"), true))
                .arg(settingsValue(QStringLiteral("ui/defaultTool")).toInt())
                .arg(settingsValue(QStringLiteral("ui/lastTool")).toInt()));
        rec(QColor(settingsString(QStringLiteral("pen/color"))).name() == m_expectedColor.name()
                && qAbs(settingsDouble(QStringLiteral("pen/width"), -1.0) - m_expectedWidth) < 0.06
                && settingsBool(QStringLiteral("ui/autostart"), false)
                && settingsBool(QStringLiteral("ui/manageAutostart"), true) == false
                && settingsString(QStringLiteral("ui/mode")) == QLatin1String("modern")
                && settingsBool(QStringLiteral("eula/accepted"), false),
            QStringLiteral("退出后校验：笔触/自启/保护/mode/eula 正确"),
            QStringLiteral("color=%1 width=%2 auto=%3 manage=%4 mode=%5 eula=%6")
                .arg(settingsString(QStringLiteral("pen/color")))
                .arg(settingsDouble(QStringLiteral("pen/width"), -1.0), 0, 'f', 1)
                .arg(settingsBool(QStringLiteral("ui/autostart"), false))
                .arg(settingsBool(QStringLiteral("ui/manageAutostart"), true))
                .arg(settingsString(QStringLiteral("ui/mode")))
                .arg(settingsBool(QStringLiteral("eula/accepted"), false)));
    } else {
        rec(m_resetPerformedInResume
                && settingsString(QStringLiteral("pen/color")).toLower() == QLatin1String("#ff3b30")
                && qAbs(settingsDouble(QStringLiteral("pen/width"), -1.0) - 4.0) < 0.01
                && settingsString(QStringLiteral("ui/theme")) == QLatin1String("dark")
                && !settingsBool(QStringLiteral("ui/startCollapsed"), true)
                && !settingsBool(QStringLiteral("ui/slideshowAuto"), true)
                && settingsValue(QStringLiteral("ui/defaultTool")).toInt() == 2
                && settingsString(QStringLiteral("ui/glass")) == QLatin1String("off"),
            QStringLiteral("resume 退出后校验：笔触默认/主题深色落盘，其余恢复项保持不变"),
            QStringLiteral("color=%1 width=%2 theme=%3 start=%4 slide=%5 tool=%6 glass=%7")
                .arg(settingsString(QStringLiteral("pen/color")))
                .arg(settingsDouble(QStringLiteral("pen/width"), -1.0), 0, 'f', 1)
                .arg(settingsString(QStringLiteral("ui/theme")))
                .arg(settingsBool(QStringLiteral("ui/startCollapsed"), true))
                .arg(settingsBool(QStringLiteral("ui/slideshowAuto"), true))
                .arg(settingsValue(QStringLiteral("ui/defaultTool")).toInt())
                .arg(settingsString(QStringLiteral("ui/glass"))));
    }

    // QML/Qt 警告统计（main.cpp 消息处理器写入 candidate_run.log）
    QFile lf(QDir(m_out).filePath(QStringLiteral("candidate_run.log")));
    int warnCount = 0;
    int backdropFallback = 0;
    QStringList warns;
    if (lf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream ts(&lf);
        ts.setEncoding(QStringConverter::Utf8);
        while (!ts.atEnd()) {
            const QString line = ts.readLine();
            if (line.contains(QStringLiteral("[WARN]")) || line.contains(QStringLiteral("[CRITICAL]"))) {
                // 隔离隐藏桌面无 DWM/DXGI 访问权时，UI-4.1 实时背景捕获按设计回退伪玻璃，
                // 会记录 [WARN] [Backdrop]；单独计入 fallback 计数，不计作 Qt/QML 告警。
                if (line.contains(QStringLiteral("[WARN] [Backdrop]"))) {
                    ++backdropFallback;
                    continue;
                }
                ++warnCount;
                if (warns.size() < 8) warns << line;
            }
        }
    }
    rec(warnCount == 0, QStringLiteral("候选 EXE 运行日志无 Qt/QML 警告"),
        QStringLiteral("warnings=%1 backdropFallback=%2 %3")
            .arg(warnCount).arg(backdropFallback).arg(warns.join(QStringLiteral(" || "))));

    finalizeReport();
    return m_fail == 0 && m_abortReason.isEmpty();
}

void Settings2SelfTest::finalizeReport() {
    writeLine(QStringLiteral("SETTINGS2 SELFTEST RESULT: %1 passed, %2 failed")
                  .arg(m_pass).arg(m_fail));
    if (!m_abortReason.isEmpty()) writeLine(QStringLiteral("[ABORT] ") + m_abortReason);
    writeLine(QStringLiteral("SETTINGS2 SELFTEST FINISHED"));
    QFile f(QDir(m_out).filePath(QStringLiteral("settings2_result.txt")));
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&f);
        ts.setEncoding(QStringConverter::Utf8);
        ts << (m_fail == 0 && m_abortReason.isEmpty() ? "PASS" : "FAIL") << "\n"
           << m_pass << " " << m_fail << "\n";
    }
}