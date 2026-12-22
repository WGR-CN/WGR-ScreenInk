// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "MainWindow.h"

#include "EulaDialog.h"
#include "Overlay.h"
#include "Toolbar.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QMenu>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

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
#endif

MainWindow::MainWindow(QObject *parent) : QObject(parent) {}

MainWindow::~MainWindow() {
    delete m_trayMenu;
}

QString MainWindow::settingsPath() const {
    return QDir(QCoreApplication::applicationDirPath()).filePath("settings.ini");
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

    // 2) 创建批注层与工具栏
    m_overlay = new Overlay;
    m_toolbar = new Toolbar;

    QSettings s(settingsPath(), QSettings::IniFormat);
    const QColor color = QColor(s.value("pen/color", "#FF3B30").toString());
    const qreal width = s.value("pen/width", 4.0).toDouble();
    m_overlay->setColor(color);
    m_overlay->setPenWidth(width);
    m_toolbar->setColor(color);
    m_toolbar->setWidth(width);
    const int lastTool = s.value("ui/lastTool", static_cast<int>(Tool::Pen)).toInt();
    m_lastDrawTool = (lastTool == static_cast<int>(Tool::Cursor)) ? Tool::Pen
                                                                 : static_cast<Tool>(lastTool);

    // 3) 工具栏 -> 批注层
    connect(m_toolbar, &Toolbar::toolSelected, this, &MainWindow::onToolSelected);
    connect(m_toolbar, &Toolbar::colorSelected, this, [this](const QColor &c) {
        m_overlay->setColor(c);
        refocusOverlay();
    });
    connect(m_toolbar, &Toolbar::widthSelected, this, [this](qreal w) {
        m_overlay->setPenWidth(w);
        refocusOverlay();
    });
    connect(m_toolbar, &Toolbar::undoRequested, this, [this] {
        m_overlay->undo();
        refocusOverlay();
    });
    connect(m_toolbar, &Toolbar::redoRequested, this, [this] {
        m_overlay->redo();
        refocusOverlay();
    });
    connect(m_toolbar, &Toolbar::clearRequested, this, [this] {
        m_overlay->clear();
        refocusOverlay();
    });
    connect(m_toolbar, &Toolbar::quitRequested, this, &MainWindow::onQuit);
    connect(m_toolbar, &Toolbar::exitSlideshowRequested, this, &MainWindow::exitSlideshow);

    // 4) 批注层 -> 工具栏
    connect(m_overlay, &Overlay::changed, this, &MainWindow::onStateChanged);
    connect(m_overlay, &Overlay::toolRequested, this, &MainWindow::applyTool);
    connect(m_overlay, &Overlay::toggleRequested, this, &MainWindow::onToggleAnnotation);

    // 5) 托盘图标
    m_tray = new QSystemTrayIcon(QApplication::windowIcon(), this);
    m_tray->setToolTip("WGR 批注 - Ctrl+Alt+D 切换批注");
    m_trayMenu = new QMenu;
    QAction *actToggle = m_trayMenu->addAction("开始 / 停止批注  (Ctrl+Alt+D)");
    connect(actToggle, &QAction::triggered, this, &MainWindow::onToggleAnnotation);
    QAction *actBar = m_trayMenu->addAction("收起 / 展开工具栏");
    connect(actBar, &QAction::triggered, this, [this] {
        if (!m_toolbar) return;
        if (m_toolbar->isVisible()) m_toolbar->collapse();
        else m_toolbar->expand();
    });
    QAction *actAuto = m_trayMenu->addAction("开机自启");
    actAuto->setCheckable(true);
    const bool autoOn = QSettings(settingsPath(), QSettings::IniFormat)
                            .value("ui/autostart", true).toBool();
    actAuto->setChecked(autoOn);
    setAutostart(autoOn);  // 每次启动同步 Run 键，exe 路径变化也能自愈
    connect(actAuto, &QAction::toggled, this, &MainWindow::setAutostart);
    m_trayMenu->addSeparator();
    QAction *actEula = m_trayMenu->addAction("查看使用须知");
    connect(actEula, &QAction::triggered, this, [] {
        EulaDialog dlg;
        dlg.setWindowTitle("使用须知（关于）- WGR");
        dlg.exec();
    });
    QAction *actQuit = m_trayMenu->addAction("退出 WGR");
    connect(actQuit, &QAction::triggered, this, &MainWindow::onQuit);
    m_tray->setContextMenu(m_trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) onToggleAnnotation();
    });

    // 7) Office 放映适配：每秒检测 PowerPoint 放映窗口，
    //    放映时工具栏自动贴屏幕最下方居中并显示“退出放映”，结束放映后自动滑回任务栏上方
    m_officeTimer = new QTimer(this);
    connect(m_officeTimer, &QTimer::timeout, this, &MainWindow::checkSlideshow);
    m_officeTimer->start(1000);
    checkSlideshow();

    // 6) 初始为鼠标模式（批注层穿透）；工具栏启动即贴边收起，两侧箭头可展开
    m_overlay->show();
    applyTool(Tool::Cursor);
    m_toolbar->placeBottomCenter();
    m_toolbar->showCollapsed();
    m_tray->show();
    return true;
}

void MainWindow::setAutostart(bool on) {
#ifdef Q_OS_WIN
    // 开机自启：写入 HKCU Run 键（仅一个字符串值，不占磁盘空间）
    QSettings run("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                  QSettings::NativeFormat);
    if (on)
        run.setValue("WGR", QString("\"%1\"").arg(
                         QDir::toNativeSeparators(QCoreApplication::applicationFilePath())));
    else
        run.remove("WGR");
#endif
    QSettings s(settingsPath(), QSettings::IniFormat);
    s.setValue("ui/autostart", on);
}

void MainWindow::refocusOverlay() {
    if (m_overlay && m_overlay->isAnnotating()) {
        raiseTopmost(m_overlay);
        m_overlay->setFocus();
    }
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

void MainWindow::checkSlideshow() {
#ifdef Q_OS_WIN
    HWND found = nullptr;
    EnumWindows(enumSlideshowProc, reinterpret_cast<LPARAM>(&found));
    m_showHwnd = reinterpret_cast<quintptr>(found);
    const bool present = found != nullptr;
    if (present != m_slideshow) {
        m_slideshow = present;
        if (m_toolbar) m_toolbar->setSlideshowMode(present);
    }
    // 置顶看门狗：放映窗口等 TOPMOST 窗口创建得更晚会盖住批注层/工具栏，
    // 每秒重新声明 TOPMOST，保证批注层永远压在放映画面之上
    if (m_overlay) {
        SetWindowPos(reinterpret_cast<HWND>(m_overlay->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (m_toolbar) m_toolbar->enforceTopmost();
#endif
}

void MainWindow::exitSlideshow() {
#ifdef Q_OS_WIN
    HWND h = reinterpret_cast<HWND>(m_showHwnd);
    if (h && IsWindow(h)) {
        // 向放映窗口发送 Esc，结束放映
        PostMessageW(h, WM_KEYDOWN, VK_ESCAPE, 0);
        PostMessageW(h, WM_KEYUP, VK_ESCAPE, 0);
    }
#endif
    m_showHwnd = 0;
    m_slideshow = false;
    if (m_toolbar) m_toolbar->setSlideshowMode(false);
}

void MainWindow::applyTool(Tool t) {
    if (t != Tool::Cursor) m_lastDrawTool = t;
    m_overlay->setTool(t);
    m_toolbar->setActive(t);
    if (t != Tool::Cursor) {
        m_overlay->raise();
        m_toolbar->raise();
        m_overlay->activateWindow();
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

void MainWindow::onQuit() {
    if (m_overlay) {
        QSettings s(settingsPath(), QSettings::IniFormat);
        s.setValue("pen/color", m_overlay->color().name());
        s.setValue("pen/width", m_overlay->penWidth());
        s.setValue("ui/lastTool", static_cast<int>(m_lastDrawTool));
    }
    qApp->quit();
}
