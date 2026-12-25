#ifndef WGRBRIDGE_H
#define WGRBRIDGE_H

#include <QObject>
#include <QColor>
#include <QTimer>

// Minimal bridge exposing annotation state to the QML prototype.
// Read-only view of core state; QML writes go through explicit slots so
// the prototype demonstrates the intended QML <-> C++ contract without
// ever letting QML touch ink caches directly.
class WgrBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QColor currentColor READ currentColor WRITE setCurrentColor NOTIFY currentColorChanged)
    Q_PROPERTY(qreal brushWidth READ brushWidth WRITE setBrushWidth NOTIFY brushWidthChanged)
    Q_PROPERTY(int tool READ tool WRITE setTool NOTIFY toolChanged)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)
    Q_PROPERTY(qreal inkOpacity READ inkOpacity WRITE setInkOpacity NOTIFY inkOpacityChanged)
    Q_PROPERTY(int pageNumber READ pageNumber NOTIFY pageNumberChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY canRedoChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(QString commitId READ commitId CONSTANT)
    Q_PROPERTY(QString engineInfo READ engineInfo CONSTANT)
    Q_PROPERTY(QString startScene READ startScene CONSTANT)

public:
    explicit WgrBridge(QObject *parent = nullptr);

    QColor currentColor() const { return m_currentColor; }
    qreal brushWidth() const { return m_brushWidth; }
    int tool() const { return m_tool; }
    bool darkMode() const { return m_darkMode; }
    qreal inkOpacity() const { return m_inkOpacity; }
    int pageNumber() const { return m_pageNumber; }
    bool canUndo() const { return m_canUndo; }
    bool canRedo() const { return m_canRedo; }
    QString appVersion() const { return QStringLiteral("v1.1-proto"); }
    QString commitId() const { return QStringLiteral("1c6ff87"); }
    QString engineInfo() const { return QStringLiteral("Qt Quick RHI"); }
    // Initial popover to open, read from WGR_SCENE (main|color|brush|menu|settings).
    QString startScene() const { return qEnvironmentVariable("WGR_SCENE"); }

public slots:
    void undo();
    void redo();
    void clearInk();

    void setCurrentColor(const QColor &c);
    void setBrushWidth(qreal w);
    void setTool(int t);
    void setDarkMode(bool d);
    void setInkOpacity(qreal o);

signals:
    void currentColorChanged();
    void brushWidthChanged();
    void toolChanged();
    void darkModeChanged();
    void inkOpacityChanged();
    void pageNumberChanged();
    void canUndoChanged();
    void canRedoChanged();

private:
    QColor m_currentColor = QColor(0xFF, 0x3B, 0x30);
    qreal m_brushWidth = 4.0;
    int m_tool = 0;
    bool m_darkMode = false;
    qreal m_inkOpacity = 1.0;
    int m_pageNumber = 1;
    bool m_canUndo = true;
    bool m_canRedo = false;

    // Simulates C++ pushing updates into QML (page flip feed).
    QTimer m_pageTimer;
};

#endif // WGRBRIDGE_H
