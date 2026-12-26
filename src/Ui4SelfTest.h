#pragma once
// WGR - Writing Glass Realtime | GPL-3.0-or-later
// UI-4 候选 EXE 进程内自测（--ui4-selftest <dir> [--ui4-mode main|fail|timeout|off|on]）。
// 直接驱动真实 MainWindow / Overlay / QmlToolbar / GlassBackdropWindow，
// 在隔离桌面用动态测试背景窗口（仅自测路径的窗口 DC 采样）验证真实 GPU 玻璃、
// 多区域、深浅主题、回退/恢复、交互、点击穿透、置顶、性能与资源。
// 不移动系统鼠标、不向用户主桌面注入输入；生产代码默认仍走屏幕 DC。
#include <QColor>
#include <QEvent>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <functional>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

class QWidget;
class QQuickItem;
class QQuickWidget;
class MainWindow;
class QmlToolbar;
class Overlay;
class WgrBridge;
class Ui4TestBackdrop;

class Ui4SelfTest : public QObject {
    Q_OBJECT
public:
    Ui4SelfTest(MainWindow *mw, const QString &outDir, const QString &mode,
                QObject *parent = nullptr);
    ~Ui4SelfTest() override;

    // 由 main() 在事件循环启动后 QTimer::singleShot(0) 调用
    void start();
    bool finishAfterExec(int exitCode);

private:
    void runMainFlow();
    void runFallbackFlow();
    void runRealCaptureFlow();   // UI-4.1：真实桌面屏幕 DC（生产路径）独立验证
    void failAndQuit(const QString &why);

    // ---- 基础设施 ----
    void rec(bool ok, const QString &name, const QString &detail = QString());
    void info(const QString &text);
    void writeLine(const QString &line);
    void finalizeReport();
    void pump(int ms);
    template <typename Pred>
    bool waitUntil(Pred cond, int timeoutMs = 2000, int stepMs = 30) {
        const int loops = qMax(1, timeoutMs / stepMs);
        for (int i = 0; i < loops; ++i) {
            if (cond()) return true;
            pump(stepMs);
        }
        return cond();
    }
    bool locateComponents();
    void setupBackdropWindow(bool useWindowDcTestHook = true);
    void teardownBackdropWindow();

    // ---- 真实输入（进程内合成事件，不操作系统鼠标） ----
    bool clickQuickItemAt(QQuickItem *it, const QPointF &local);
    bool clickQuickItem(QQuickItem *it);
    bool clickWidget(QWidget *w, const QPointF &local);
    void overlayMouse(QEvent::Type type, const QPointF &pos,
                      Qt::MouseButton button, Qt::MouseButtons buttons);
    void drawStroke(const QVector<QPointF> &pts);

    // ---- QML 树查询 ----
    bool effVisible(QQuickItem *it) const;
    void collectItems(QQuickItem *it, QList<QQuickItem *> &out, bool visibleOnly) const;
    QQuickItem *findItem(const std::function<bool(QQuickItem *)> &pred,
                         bool visibleOnly = true) const;
    QList<QQuickItem *> findAllItems(
        const std::function<bool(QQuickItem *)> &pred,
        bool visibleOnly = true) const;
    QQuickItem *findTip(const QString &tip) const;
    QQuickItem *findText(const QString &text, bool exact = true) const;
    QQuickItem *findSlider() const;
    QQuickItem *findIconButton(const QString &icon) const;
    QQuickItem *findColorSwatch(const QColor &c, int size) const;
    QColor mainGlassTint() const;
    QQuickItem *mainGlassPanel() const;

    // ---- 窗口 / 系统 ----
    QList<QWidget *> visibleHandles() const;
    bool expandByHandle();
    bool collapseByToolbarButton();
    bool openPopupByTip(const QString &tip, const QString &expectedPopup);
    void closePopup();
    bool expandWithGlassLatency(int &activationMs);
    int zRankOf(HWND h) const;
    QImage captureBgWindowPhysical() const;
    QImage captureScreenPhysical(const QRect &physRect, bool *ok = nullptr) const;
    QImage compositeFrame(bool includeHandles = true) const;
    QImage compositeFromScreenCapture(bool includeHandles = true) const;

    // ---- 截图 ----
    bool captureLive(const QString &name, bool saveRawFb = true);
    bool saveImage(const QImage &img, const QString &name);

    // ---- 采样 ----
    struct ProcStats {
        quint64 workingSet = 0;
        quint64 privateBytes = 0;
        quint32 handles = 0;
        quint32 gdi = 0;
        quint32 user = 0;
    };
    ProcStats sampleStats() const;
    double processCpuSeconds() const;
    double meanLumaRegion(const QImage &img, const QRect &area) const;
    double meanAbsDiffRegion(const QImage &a, const QImage &b, const QRect &area) const;
    double edgeEnergyRegion(const QImage &img, const QRect &area) const;
    int alphaPercent(int x, int y) const;
    bool pointInAnyRegion(double x, double y, double margin = 0.0) const;

    // ---- 测试阶段 ----
    bool testStartup();
    bool testLiveActivation();
    bool testLiveMetricsAndDynamic();
    bool testAlphaAndBlur();
    bool testApplyThemeAndScreenshot();
    bool testPopupsAndSettings();
    bool testInteractions();
    bool testAnimationAndCollapse();
    bool testOffAndRecover();
    void recordVideoFrames();

    MainWindow *m_w = nullptr;
    QString m_out;
    QString m_mode = QStringLiteral("main");
    bool m_running = false;
    bool m_finished = false;
    bool m_exitRequested = false;
    QString m_abortReason;

    QmlToolbar *m_qt = nullptr;
    QQuickWidget *m_view = nullptr;
    QQuickItem *m_root = nullptr;
    WgrBridge *m_bridge = nullptr;
    Overlay *m_overlay = nullptr;
    Ui4TestBackdrop *m_bg = nullptr;
    HWND m_bgHwnd = nullptr;

    int m_pass = 0;
    int m_fail = 0;
    QStringList m_report;
    QJsonObject m_summary;

    // 指标缓存（供报告汇总）
    QString m_glInfo;
    int m_activationMs = -1;
    double m_darkLuma = -1.0;
    double m_lightLuma = -1.0;
    double m_blurRatio = -1.0;
    double m_bgEdge = -1.0;
    double m_glassEdge = -1.0;
    double m_dynamicFbDiff = -1.0;
    int m_regionCountToolbar = 0;
    int m_regionCountPopup = 0;
    int m_regionCountSettings = 0;
    QImage m_lastFull;
    QImage m_lastCrop;
    QRect m_captureScreenRect;
    QImage m_darkFb;
    QImage m_lightFb;
};
