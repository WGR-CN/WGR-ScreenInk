#include "WgrBridge.h"
#include <QDebug>

WgrBridge::WgrBridge(QObject *parent)
    : QObject(parent)
{
    // Demo only: pretend the core pushes page flips every 3 seconds.
    connect(&m_pageTimer, &QTimer::timeout, this, [this]() {
        m_pageNumber++;
        emit pageNumberChanged();
    });
    m_pageTimer.start(3000);
}

void WgrBridge::undo()
{
    m_canRedo = true;
    emit canRedoChanged();
    qDebug() << "[WgrBridge] undo requested (core stub)";
}

void WgrBridge::redo()
{
    qDebug() << "[WgrBridge] redo requested (core stub)";
}

void WgrBridge::clearInk()
{
    m_canUndo = false;
    m_canRedo = false;
    emit canUndoChanged();
    emit canRedoChanged();
    qDebug() << "[WgrBridge] clear ink requested (core stub)";
}

void WgrBridge::setCurrentColor(const QColor &c)
{
    if (c != m_currentColor) {
        m_currentColor = c;
        emit currentColorChanged();
        qDebug() << "[WgrBridge] color ->" << c.name();
    }
}

void WgrBridge::setBrushWidth(qreal w)
{
    if (!qFuzzyCompare(w, m_brushWidth)) {
        m_brushWidth = w;
        emit brushWidthChanged();
    }
}

void WgrBridge::setTool(int t)
{
    if (t != m_tool) {
        m_tool = t;
        m_canUndo = true;
        emit toolChanged();
        emit canUndoChanged();
        qDebug() << "[WgrBridge] tool ->" << t;
    }
}

void WgrBridge::setDarkMode(bool d)
{
    if (d != m_darkMode) {
        m_darkMode = d;
        emit darkModeChanged();
    }
}

void WgrBridge::setInkOpacity(qreal o)
{
    if (!qFuzzyCompare(o, m_inkOpacity)) {
        m_inkOpacity = o;
        emit inkOpacityChanged();
    }
}
