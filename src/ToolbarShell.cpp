// WGR - Writing Glass Realtime | GPL-3.0-or-later
#include "ToolbarShell.h"
#include "Toolbar.h"
#include <QtGlobal>

#ifdef WGR_QML_UI
#include "QmlToolbar.h"
#endif

ToolbarShell *ToolbarShell::create(const QString &mode, QObject *parent) {
    auto *s = new ToolbarShell(parent);
#ifdef WGR_QML_UI
    if (mode == QLatin1String("modern")) {
        auto *t = new QmlToolbar;
        s->m_modern = t;
        s->m_implModern = true;
        s->bindForward(t);
        return s;
    }
#else
    if (mode == QLatin1String("modern"))
        qWarning("ui/mode=modern requested but built without WGR_QML_UI; fallback to classic");
#endif
    auto *t = new Toolbar;
    s->m_classic = t;
    s->bindForward(t);
    return s;
}

ToolbarShell::~ToolbarShell() {
    // 两个实现窗口在 MainWindow 销毁时随之销毁；此处由 Qt 父子关系兜底
}

ToolbarShell::ToolbarShell(QObject *parent) : QObject(parent) {}

void ToolbarShell::setActive(Tool t) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setActive(t); return; }
#endif
    m_classic->setActive(t);
}

void ToolbarShell::setColor(const QColor &c) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setColor(c); return; }
#endif
    m_classic->setColor(c);
}

void ToolbarShell::setWidth(qreal w) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setWidth(w); return; }
#endif
    m_classic->setWidth(w);
}

void ToolbarShell::setUndoRedo(bool undo, bool redo) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setUndoRedo(undo, redo); return; }
#endif
    m_classic->setUndoRedo(undo, redo);
}

void ToolbarShell::setPageInfo(int current, int total) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setPageInfo(current, total); return; }
#endif
    m_classic->setPageInfo(current, total);
}

void ToolbarShell::placeBottomCenter() {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->placeBottomCenter(); return; }
#endif
    m_classic->placeBottomCenter();
}

void ToolbarShell::placeBottomEdge() {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->placeBottomEdge(); return; }
#endif
    m_classic->placeBottomEdge();
}

void ToolbarShell::showAnimated() {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->showAnimated(); return; }
#endif
    m_classic->showAnimated();
}

void ToolbarShell::setSlideshowMode(bool on) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setSlideshowMode(on); return; }
#endif
    m_classic->setSlideshowMode(on);
}

void ToolbarShell::collapse() {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->collapse(); return; }
#endif
    m_classic->collapse();
}

void ToolbarShell::expand() {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->expand(); return; }
#endif
    m_classic->expand();
}

void ToolbarShell::showCollapsed() {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->showCollapsed(); return; }
#endif
    m_classic->showCollapsed();
}

void ToolbarShell::setAutostart(bool on) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setAutostart(on); return; }
#endif
    Q_UNUSED(on);   // classic 工具栏无自启开关显示
}

void ToolbarShell::setDarkTheme(bool dark) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setDarkTheme(dark); return; }
#endif
    Q_UNUSED(dark);
}

void ToolbarShell::setFollowSystemTheme(bool enabled) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setFollowSystemTheme(enabled); return; }
#endif
    Q_UNUSED(enabled);
}

void ToolbarShell::setGlassMode(const QString &mode) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setGlassMode(mode); return; }
#endif
    Q_UNUSED(mode);
}

void ToolbarShell::setStartupCollapsed(bool collapsed) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setStartupCollapsed(collapsed); return; }
#endif
    Q_UNUSED(collapsed);
}

void ToolbarShell::setSlideshowAuto(bool enabled) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setSlideshowAuto(enabled); return; }
#endif
    Q_UNUSED(enabled);
}

void ToolbarShell::setDefaultTool(int tool) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setDefaultTool(tool); return; }
#endif
    Q_UNUSED(tool);
}

void ToolbarShell::setAutoCheckUpdate(bool enabled) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setAutoCheckUpdate(enabled); return; }
#endif
    Q_UNUSED(enabled);
}

void ToolbarShell::setUpdaterStatus(const QString &status) {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->setUpdaterStatus(status); return; }
#endif
    Q_UNUSED(status);
}

void ToolbarShell::openSettings() {
#ifdef WGR_QML_UI
    if (m_implModern) m_modern->openSettings();
#endif
}

bool ToolbarShell::isCollapsed() const {
#ifdef WGR_QML_UI
    if (m_implModern) return m_modern->isCollapsed();
#endif
    return m_classic->isCollapsed();
}

bool ToolbarShell::isShown() const {
#ifdef WGR_QML_UI
    if (m_implModern) return m_modern->isShown();
#endif
    return m_classic->isVisible();
}

void ToolbarShell::enforceTopmost() {
#ifdef WGR_QML_UI
    if (m_implModern) { m_modern->enforceTopmost(); return; }
#endif
    m_classic->enforceTopmost();
}

void ToolbarShell::bindForward(Toolbar *t) {
    connect(t, &Toolbar::toolSelected, this, &ToolbarShell::toolSelected);
    connect(t, &Toolbar::colorSelected, this, &ToolbarShell::colorSelected);
    connect(t, &Toolbar::widthSelected, this, &ToolbarShell::widthSelected);
    connect(t, &Toolbar::undoRequested, this, &ToolbarShell::undoRequested);
    connect(t, &Toolbar::redoRequested, this, &ToolbarShell::redoRequested);
    connect(t, &Toolbar::clearRequested, this, &ToolbarShell::clearRequested);
    connect(t, &Toolbar::quitRequested, this, &ToolbarShell::quitRequested);
    connect(t, &Toolbar::exitSlideshowRequested, this, &ToolbarShell::exitSlideshowRequested);
    connect(t, &Toolbar::pageFlipRequested, this, &ToolbarShell::pageFlipRequested);
}

void ToolbarShell::bindForward(QmlToolbar *t) {
#ifdef WGR_QML_UI
    connect(t, &QmlToolbar::toolSelected, this, &ToolbarShell::toolSelected);
    connect(t, &QmlToolbar::colorSelected, this, &ToolbarShell::colorSelected);
    connect(t, &QmlToolbar::widthSelected, this, &ToolbarShell::widthSelected);
    connect(t, &QmlToolbar::undoRequested, this, &ToolbarShell::undoRequested);
    connect(t, &QmlToolbar::redoRequested, this, &ToolbarShell::redoRequested);
    connect(t, &QmlToolbar::clearRequested, this, &ToolbarShell::clearRequested);
    connect(t, &QmlToolbar::quitRequested, this, &ToolbarShell::quitRequested);
    connect(t, &QmlToolbar::exitSlideshowRequested, this, &ToolbarShell::exitSlideshowRequested);
    connect(t, &QmlToolbar::pageFlipRequested, this, &ToolbarShell::pageFlipRequested);
    connect(t, &QmlToolbar::autostartToggleRequested, this, &ToolbarShell::autostartToggleRequested);
    connect(t, &QmlToolbar::themeChanged, this, &ToolbarShell::themeChanged);
    connect(t, &QmlToolbar::themeRequested, this, &ToolbarShell::themeRequested);
    connect(t, &QmlToolbar::followSystemThemeRequested, this, &ToolbarShell::followSystemThemeRequested);
    connect(t, &QmlToolbar::glassModeRequested, this, &ToolbarShell::glassModeRequested);
    connect(t, &QmlToolbar::startupCollapsedRequested, this, &ToolbarShell::startupCollapsedRequested);
    connect(t, &QmlToolbar::slideshowAutoRequested, this, &ToolbarShell::slideshowAutoRequested);
    connect(t, &QmlToolbar::defaultToolRequested, this, &ToolbarShell::defaultToolRequested);
    connect(t, &QmlToolbar::settingsColorRequested, this, &ToolbarShell::settingsColorRequested);
    connect(t, &QmlToolbar::settingsWidthRequested, this, &ToolbarShell::settingsWidthRequested);
    connect(t, &QmlToolbar::resetPenDefaultsRequested, this, &ToolbarShell::resetPenDefaultsRequested);
    connect(t, &QmlToolbar::resetSettingsRequested, this, &ToolbarShell::resetSettingsRequested);
    connect(t, &QmlToolbar::autoCheckUpdateRequested, this, &ToolbarShell::autoCheckUpdateRequested);
    connect(t, &QmlToolbar::checkUpdateRequested, this, &ToolbarShell::checkUpdateRequested);
#else
    Q_UNUSED(t);
#endif
}
