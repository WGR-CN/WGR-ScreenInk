// WGR - Writing Glass Realtime | GPL-3.0-or-later
#include "WgrBridge.h"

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
