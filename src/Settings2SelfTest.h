#pragma once
// WGR - Writing Glass Realtime | GPL-3.0-or-later
// Settings-2 进程内自测（--settings2-selftest / --settings2-resume）。
// 仅隔离桌面使用：不移动系统鼠标、不注入主桌面键盘，验证设置中心真实控件 ->
// settings.ini -> Overlay / QmlToolbar / 托盘同步 -> 重启恢复 -> 恢复默认。
#include <QColor>
#include <QImage>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <functional>

class QAction;
class QQuickItem;
class QQuickWidget;
class MainWindow;
class Overlay;
class QmlToolbar;
class WgrBridge;

class Settings2SelfTest : public QObject {
    Q_OBJECT
public:
    Settings2SelfTest(MainWindow *mw, const QString &outDir, bool resumeMode,
                      QObject *parent = nullptr);
    ~Settings2SelfTest() override;

    void start();
    bool finishAfterExec(int exitCode);

private:
    // ---- flows ----
    void runMainFlow();
    void runResumeFlow();
    void failAndQuit(const QString &why);

    // ---- reporting ----
    void rec(bool ok, const QString &name, const QString &detail = QString());
    void info(const QString &text);
    void writeLine(const QString &line);
    void finalizeReport();

    // ---- event pump ----
    void pump(int ms);
    template <typename Pred>
    bool waitUntil(Pred cond, int timeoutMs = 1800, int stepMs = 40) {
        const int loops = qMax(1, timeoutMs / stepMs);
        for (int i = 0; i < loops; ++i) {
            if (cond()) return true;
            pump(stepMs);
        }
        return cond();
    }

    // ---- input (in-process synthesized events only) ----
    bool clickQuickItemAt(QQuickItem *it, const QPointF &local);
    bool clickQuickItem(QQuickItem *it);
    bool clickNav(int index);
    bool clickChoiceOption(const QString &choiceName, const QString &optionText);
    bool clickSwatch(const QString &hex);
    bool clickButton(const QString &objectName);

    // ---- QML tree helpers ----
    bool effVisible(QQuickItem *it) const;
    void collectItems(QQuickItem *it, QList<QQuickItem *> &out, bool visibleOnly) const;
    QList<QQuickItem *> allItems(bool visibleOnly) const;
    QQuickItem *findItem(const std::function<bool(QQuickItem *)> &pred,
                         bool visibleOnly = true) const;
    QList<QQuickItem *> findAllItems(
        const std::function<bool(QQuickItem *)> &pred, bool visibleOnly = true) const;
    QQuickItem *findByName(const QString &name) const;
    QQuickItem *findText(const QString &text, bool exact = true) const;
    QQuickItem *findChoiceOption(const QString &choiceName, const QString &optionText) const;
    QList<QQuickItem *> findSwitches() const;
    int countVisibleText(const QString &text) const;
    int countChoices() const;
    bool scrollToItem(QQuickItem *it);
    void scrollTop();
    void gotoPage(int index);

    // ---- window / settings ----
    QString settingsPath() const;
    QVariant settingsValue(const QString &key, const QVariant &def = QVariant()) const;
    bool settingsBool(const QString &key, bool def) const;
    QString settingsString(const QString &key, const QString &def = QString()) const;
    qreal settingsDouble(const QString &key, qreal def) const;
    QAction *trayAction(const QString &prefix) const;
    bool openSettingsViaTray();
    void closePopup();
    bool capture(const QString &name);
    void captureTour(const QString &theme);
    static QString toolName(int t);

    // ---- sub-flows (main) ----
    bool testStartupAndOpen();
    bool testGeneralPage();
    bool testAnnotationPage();
    bool testAppearanceThemeAndTour();
    bool testGestureAndShortcuts();
    bool testAboutResetAndDiagnostics();
    bool testSlideshowAutoBehavior();
    bool testFinalPersistAndExit();
    // ---- sub-flows (resume) ----
    bool testResumeLoadedState();
    bool testResumeInteractionsAndExit();

    MainWindow *m_w = nullptr;
    QString m_out;
    bool m_resume = false;
    bool m_running = false;
    bool m_finished = false;
    bool m_exitRequestedByTest = false;
    QString m_abortReason;

    QmlToolbar *m_qt = nullptr;
    QQuickWidget *m_view = nullptr;
    QQuickItem *m_root = nullptr;
    WgrBridge *m_bridge = nullptr;
    Overlay *m_overlay = nullptr;

    int m_pass = 0;
    int m_fail = 0;
    QStringList m_report;

    // expectations recorded for finishAfterExec verification
    QColor m_expectedColor;
    qreal m_expectedWidth = 4.0;
    int m_expectedDefaultTool = 1;
    bool m_expectedExit = true;
    bool m_resetPerformedInResume = false;
};