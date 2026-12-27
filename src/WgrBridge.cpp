// WGR - Writing Glass Realtime | GPL-3.0-or-later
#include "WgrBridge.h"

#include <QtGlobal>

WgrBridge::WgrBridge(QObject *parent) : QObject(parent) {}

// 统一的同值短路 setter：宿主 <-> QML 状态镜像不会形成 NOTIFY 回环
void WgrBridge::setQmlTool(int t) {
    if (m_qmlTool == t) return;
    m_qmlTool = t;
    emit qmlToolChanged(m_qmlTool);
}

void WgrBridge::setCurrentColor(const QColor &c) {
    if (m_currentColor == c) return;
    m_currentColor = c;
    emit currentColorChanged(m_currentColor);
}

void WgrBridge::setBrushWidth(qreal w) {
    if (qFuzzyCompare(m_brushWidth, w)) return;
    m_brushWidth = w;
    emit brushWidthChanged(m_brushWidth);
}

void WgrBridge::setCanUndo(bool v) {
    if (m_canUndo == v) return;
    m_canUndo = v;
    emit canUndoChanged(v);
}

void WgrBridge::setCanRedo(bool v) {
    if (m_canRedo == v) return;
    m_canRedo = v;
    emit canRedoChanged(v);
}

void WgrBridge::setDarkMode(bool v) {
    if (m_darkMode == v) return;
    m_darkMode = v;
    emit darkModeChanged(v);
}

void WgrBridge::setFollowSystemTheme(bool v) {
    if (m_followSystemTheme == v) return;
    m_followSystemTheme = v;
    emit followSystemThemeChanged(v);
}

void WgrBridge::setSlideshow(bool v) {
    if (m_slideshow == v) return;
    m_slideshow = v;
    emit slideshowChanged(v);
}

void WgrBridge::setPageCurrent(int v) {
    if (m_pageCurrent == v) return;
    m_pageCurrent = v;
    emit pageInfoChanged();
}

void WgrBridge::setPageTotal(int v) {
    if (m_pageTotal == v) return;
    m_pageTotal = v;
    emit pageInfoChanged();
}

void WgrBridge::setCollapsed(bool v) {
    if (m_collapsed == v) return;
    m_collapsed = v;
    if (v) pushPopup(QString());   // 收起时强制关闭弹层
    emit collapsedChanged(v);
}

void WgrBridge::setAutostart(bool v) {
    if (m_autostart == v) return;
    m_autostart = v;
    emit autostartChanged(v);
}

void WgrBridge::pushPopup(const QString &name) {
    if (m_popup == name) return;
    m_popup = name;
    emit popupChanged();
}

void WgrBridge::setLiveBackdrop(bool v) {
    if (m_liveBackdrop == v) return;
    m_liveBackdrop = v;
    emit liveBackdropChanged(v);
}

void WgrBridge::setGlassBackend(const QString &backend) {
    if (m_glassBackend == backend) return;
    m_glassBackend = backend;
    emit glassBackendChanged(backend);
}

void WgrBridge::setGlassMode(const QString &mode) {
    if (m_glassMode == mode) return;
    m_glassMode = mode;
    emit glassModeChanged(m_glassMode);
}

void WgrBridge::setStartupCollapsed(bool v) {
    if (m_startupCollapsed == v) return;
    m_startupCollapsed = v;
    emit startupCollapsedChanged(v);
}

void WgrBridge::setSlideshowAuto(bool v) {
    if (m_slideshowAuto == v) return;
    m_slideshowAuto = v;
    emit slideshowAutoChanged(v);
}

void WgrBridge::setDefaultTool(int tool) {
    if (m_defaultTool == tool) return;
    m_defaultTool = tool;
    emit defaultToolChanged(tool);
}

void WgrBridge::setSettingsPath(const QString &path) {
    if (m_settingsPath == path) return;
    m_settingsPath = path;
    emit settingsPathChanged(path);
}

void WgrBridge::setAutoCheckUpdate(bool v) {
    if (m_autoCheckUpdate == v) return;
    m_autoCheckUpdate = v;
    emit autoCheckUpdateChanged(v);
}

void WgrBridge::setUpdateStatus(const QString &s) {
    if (m_updateStatus == s) return;
    m_updateStatus = s;
    emit updateStatusChanged(s);
}

QString WgrBridge::qtVersion() const {
    return QString::fromLatin1(qVersion());
}