#pragma once
// WGR - Writing Glass Realtime | GPL-3.0-or-later
// UI-3 候选 EXE 进程内自测（仅 --ui3-selftest / --ui3-resume 命令行触发）。
// 直接驱动真实 MainWindow / Overlay / QmlToolbar / 托盘菜单，不移动系统鼠标、
// 不向用户主桌面注入键盘；用于隔离桌面上对最终候选 EXE 做交互完整性验证。
#include <QColor>
#include <QEvent>
#include <QImage>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <functional>

class QAction;
class QWidget;
class MainWindow;
class QQuickItem;
class QQuickWidget;
class QmlToolbar;
class Overlay;
class WgrBridge;

class Ui3SelfTest : public QObject {
    Q_OBJECT
public:
    Ui3SelfTest(MainWindow *mw, const QString &outDir, bool resumeMode,
                QObject *parent = nullptr);
    ~Ui3SelfTest() override;

    // 由 main() 在事件循环启动后 QTimer::singleShot(0) 调用
    void start();
    // 事件循环退出后由 main() 调用：补齐退出后 settings 校验并落盘报告
    bool finishAfterExec(int exitCode);

private:
    // ---- 流程 ----
    void runMainFlow();
    void runResumeFlow();
    void failAndQuit(const QString &why);

    // ---- 断言 / 报告 ----
    void rec(bool ok, const QString &name, const QString &detail = QString());
    void info(const QString &text);
    void writeLine(const QString &line);
    void finalizeReport();

    // ---- 事件泵 ----
    void pump(int ms);
    template <typename Pred>
    bool waitUntil(Pred cond, int timeoutMs = 1600, int stepMs = 40) {
        const int loops = qMax(1, timeoutMs / stepMs);
        for (int i = 0; i < loops; ++i) {
            if (cond()) return true;
            pump(stepMs);
        }
        return cond();
    }

    // ---- 真实输入（进程内合成事件，不操作系统鼠标） ----
    bool clickQuickItemAt(QQuickItem *it, const QPointF &local);
    bool clickQuickItem(QQuickItem *it);
    bool clickWidget(QWidget *w, const QPointF &local);
    void overlayMouse(QEvent::Type type, const QPointF &pos,
                      Qt::MouseButton button, Qt::MouseButtons buttons);
    void drawStroke(const QVector<QPointF> &pts, bool highlighter = false);

    // ---- QML 树查询 ----
    bool effVisible(QQuickItem *it) const;
    void collectItems(QQuickItem *it, QList<QQuickItem *> &out,
                      bool visibleOnly) const;
    QQuickItem *findItem(const std::function<bool(QQuickItem *)> &pred,
                         bool visibleOnly = true) const;
    QList<QQuickItem *> findAllItems(
        const std::function<bool(QQuickItem *)> &pred,
        bool visibleOnly = true) const;
    QQuickItem *findTip(const QString &tip) const;
    QQuickItem *findText(const QString &text, bool exact = true) const;
    QQuickItem *findIconButton(const QString &icon) const;
    QQuickItem *findSlider() const;
    QList<QQuickItem *> findSwitches() const;
    QColor mainGlassTint() const;
    QQuickItem *findColorSwatch(const QColor &c, int size) const;
    QList<QColor> recentDotColors() const;
    int countVisibleText(const QString &text) const;

    // ---- 窗口 / 系统状态 ----
    QList<QWidget *> visibleHandles() const;
    bool clickHandle(QWidget *h);
    bool expandByHandle();
    bool collapseByToolbarButton();
    bool openPopupByTip(const QString &tip, const QString &expectedPopup);
    void closePopup();
    QString settingsPath() const;
    QVariant settingsValue(const QString &key, const QVariant &def = QVariant()) const;
    bool settingsBool(const QString &key, bool def) const;
    QString settingsString(const QString &key, const QString &def = QString()) const;
    qreal settingsDouble(const QString &key, qreal def) const;
    QAction *trayAction(const QString &prefix) const;
    QStringList trayActionTexts() const;

    // ---- 截图（候选进程真实渲染 + 中性测试画布合成） ----
    bool capture(const QString &name);
    QColor sampleLastCaptureAt(const QPointF &overlayLocal) const;

    // ---- 资源采样 ----
    struct ProcStats {
        quint64 workingSet = 0;
        quint64 privateBytes = 0;
        quint32 handles = 0;
        quint32 gdi = 0;
        quint32 user = 0;
    };
    ProcStats sampleStats() const;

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
    QImage m_lastCapture;
    QRect m_lastCaptureScreenRect;

    // 主流程中跨步骤保留的期望值（供退出后校验）
    QColor m_expectedColor;
    qreal m_expectedWidth = 4.0;
    int m_expectedLastTool = 1;
    bool m_expectedAutostart = false;
    QString m_expectedTheme;

    // ---- 子流程 ----
    bool testStartup();
    bool testToolButtons();
    bool testDrawingUndoRedoClear();
    bool testColorPicker();
    bool testBrushPanel();
    bool testMenuAndTheme();
    bool testSettingsCenter();
    bool testTrayMenu();
    bool testSlideshow();
    bool testStressAndGeometry();
    bool testMajorUpdateDialog();
    bool testExitViaMenu();
    bool testResumeChecks();
};