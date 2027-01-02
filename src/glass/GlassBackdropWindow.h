#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
// 透明 GPU 液态玻璃窗口（Phase 2）：QOpenGLWidget 顶层窗口 + GlassRenderer + BackdropSource。
//
// 设计边界：
//   - 不依赖、不修改 Toolbar / Overlay / MainWindow；不接入生产 WGR.exe；
//   - 复用 GlassRenderer（不重复实现任何 Shader）与 GlassConfig 默认参数（不擅自改默认值）；
//   - 原生窗口样式 WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW
//     （Qt 因 WA_TranslucentBackground 会自动补 WS_EX_LAYERED，实测不影响 WDA 生效）
//     —— 鼠标穿透、点击/显示均不抢焦点、不进任务栏、不干扰桌面操作；
//   - 捕获排除：Windows 10 2004+ 使用 WDA_EXCLUDEFROMCAPTURE；Windows 10 1709–19041
//     之前使用 WCA_EXCLUDED_FROM_DDA 从 DXGI Desktop Duplication 排除玻璃窗口
//     （早期 Win10 上 WDA_EXCLUDEFROMCAPTURE 会退化为 WDA_MONITOR 导致捕获黑块）。
//     Win11 23H2 原 WDA 路径保持不变（实测 BitBlt 开/关行为符合预期，生产无自捕获）；
//   - Z 序：跟随目标窗口正下方（有目标时），无目标 HWND_TOPMOST 兜底；
//     目标矩形与自身高度未变化时跳过 SetWindowPos（降低 DWM 干扰），每 60 帧重申一次 Z 序；
//   - 采样架构（性能关键）：BitBlt 与 DWM 合成同步，GUI 线程直采会阻塞渲染帧
//     （实测 18.7ms/帧 → 30fps 掉到 ~20fps）。故 BitBlt 移入工作线程连续采样，
//     GUI 线程每帧仅取最新帧上传渲染，采样与渲染流水线并行。
//
// 线程：GL 渲染与窗口操作全部在 GUI 线程；BitBlt 采样在独立工作线程，
//       两线程仅通过互斥锁保护的最新帧缓冲交换。QOpenGLWidget 透明顶层行为的
//       实际效果由独立测试程序实测验证。
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <QElapsedTimer>
#include <QOpenGLWidget>
#include <QTimer>
#include <QString>
#include <QImage>
#include <QVector>
#include <QRectF>
#include "GlassRenderer.h"
#include "BackdropSource.h"

// UI-4：区域坐标用窗口逻辑像素（左上原点），paintGL 时换算成 GL 物理像素。
struct GlassRegionLogical {
    QRectF rect;
    qreal radius = 18.0;
    qreal opacity = 1.0;
    bool operator==(const GlassRegionLogical &o) const {
        return rect == o.rect && radius == o.radius && opacity == o.opacity;
    }
};

class GlassBackdropWindow : public QOpenGLWidget {
    Q_OBJECT
public:
    // 跟随模式：
    //   BelowWithGap —— 贴在目标窗口正下方（间距 8px，宽度随目标），Phase 2 测试用
    //   Aligned      —— 与目标窗口内的内容矩形精确对齐（Toolbar 集成用：
    //                   玻璃铺在 QSS 面板正后方，Z 序插在目标窗口正下）
    //   ExactWindow  —— 与目标窗口完全同矩形（UI-4 QML 多区域玻璃用）
    enum class FollowMode { BelowWithGap, Aligned, ExactWindow };

    explicit GlassBackdropWindow(QWidget *parent = nullptr);
    ~GlassBackdropWindow() override;

    void start(int fps = 30);              // 显示（不抢焦点）并启动采样循环
    void stop();                           // 停止采样循环与工作线程并隐藏
    void setFollowTarget(HWND hwndBelow);  // 跟随的目标窗口（玻璃在其 Z 序正下方）
    void setFollowMode(FollowMode mode);   // 跟随模式（见 FollowMode 注释）
    // Aligned 模式：内容矩形相对目标窗口左上角（逻辑像素），随目标 resize 更新
    void setFollowContentRect(const QRect &contentLogical);
    HWND followTarget() const { return m_hwndBelow; }
    HWND nativeHwnd() const { return m_hwndSelf.load(); }   // 宿主做 Z 序联动 / WDA 探测用
    void reassertFollow();                 // 强制下一帧重新断言位置与 Z 序（层级看门狗联动）
    void alignToTargetNow();               // 立即按当前跟随模式对齐位置与 Z 序（宿主窗口动效逐帧同步用）
    void setCaptureExcluded(bool on);      // 捕获排除开关（探测/截图验证用；Win10 自动选 WDA/WCA）
    bool captureExcluded() const { return m_captureExcluded; }
    GlassRenderer &renderer() { return m_renderer; }
    BackdropSource::Stats backdropStats() const;   // 采样统计快照（互斥拷贝）
    double fps() const { return m_fpsShown; }              // 实际 paintGL 完成帧率（1s 窗口）
    // UI-4.1 分阶段耗时（渲染器实测）与缓存/渲染计数
    double uploadMsAvg() const { return m_renderer.uploadMsAvg(); }
    double blurMsAvg() const { return m_renderer.blurMsAvg(); }
    double compositeMsAvg() const { return m_renderer.compositeMsAvg(); }
    double setBackgroundMsAvg() const { return m_setBgMsAvg; }
    double paintMsAvg() const { return m_paintMsAvg; }     // GUI 线程 paintGL CPU 提交耗时
    quint64 renderedFrames() const { return m_renderedFrames; }
    quint64 uploadCount() const { return m_renderer.uploadCount(); }
    quint64 blurRunCount() const { return m_renderer.blurRunCount(); }
    quint64 blurReuseCount() const { return m_renderer.blurReuseCount(); }
    quint64 compositeRunCount() const { return m_renderer.compositeRunCount(); }
    quint64 fboRebuildCount() const { return m_renderer.fboRebuildCount(); }
    bool glOk() const { return m_glOk; }
    const QString &glInfo() const { return m_glInfo; }

    // —— UI-4 多区域与主题 ——
    // 设置区域后只在这些圆角矩形内合成玻璃，其余像素保持全透明。
    // 未设置区域（空列表）时退回整窗单矩形（历史行为）。
    void setGlassRegions(const QVector<GlassRegionLogical> &regions);
    void clearGlassRegions();
    bool regionMode() const { return m_useRegions; }
    int regionCount() const { return m_regions.size(); }
    void setThemeDark(bool dark);
    bool themeDark() const { return m_darkTheme; }
    // 隔离验证专用：非空时将背景采样切到该窗口 DC（生产必须保持 nullptr）
    void setCaptureWindow(HWND hwnd) { m_captureWindow.store(hwnd); }
    HWND captureWindow() const { return m_captureWindow.load(); }
    // 显式释放 GL 资源（上下文 current 时执行，自测/销毁用）
    void releaseGlResources();

signals:
    void glReady(bool ok, const QString &info);
    void statsUpdated(double fps, double sampleMs, bool sampleOk, const QString &sampleError);

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeEvent(QResizeEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    bool event(QEvent *e) override;

private:
    void applyNativeFlags();
    void applyCaptureExclusion();  // 按 Windows 构建号选择 WDA_EXCLUDEFROMCAPTURE 或 WCA_EXCLUDED_FROM_DDA
    void sampleFrame();
    void onCaptureReady();        // 捕获线程新帧到达 → GUI 立即消费并呈现（与 BitBlt 错峰）
    void scheduleNextTick();
    void syncFollowAndZOrder();
    void captureLoop();            // 工作线程主体：BitBlt 连续采样，不触碰任何 GL

    GlassRenderer m_renderer;
    QTimer m_timer;
    std::atomic<HWND> m_hwndSelf{nullptr};
    HWND m_hwndBelow = nullptr;
    FollowMode m_followMode = FollowMode::BelowWithGap;
    QRect m_followContent;                 // Aligned：内容矩形（相对目标窗口左上，逻辑 px）
    bool m_glOk = false;
    QString m_glInfo;
    bool m_captureExcluded = true;
    bool m_flagsApplied = false;
    GlassConfig m_cfg = GlassConfig::modernDark();
    bool m_darkTheme = true;
    QVector<GlassRegionLogical> m_regions;
    bool m_useRegions = false;
    std::atomic<HWND> m_captureWindow{nullptr};
    int m_fps = 30;
    bool m_running = false;        // start()..stop() 生命周期（隐藏只暂停，不退出）
    bool m_needsRender = false;    // 由区域/主题/新帧/曝光触发的脏标记
    quint64 m_frameCount = 0;      // 统计窗口内实际 paintGL 帧数
    quint64 m_renderedFrames = 0;  // 累计实际 paintGL 帧数
    qint64 m_lastStatsMs = 0;      // 上次统计上报时刻
    double m_fpsShown = 0.0;
    double m_setBgMsAvg = 0.0;     // GUI 线程 setBackgroundTexture 提交耗时
    double m_paintMsAvg = 0.0;     // GUI 线程 paintGL 耗时（指数滑动）
    QElapsedTimer m_tickClock;
    std::atomic<bool> m_visibleCapture{false};
    std::condition_variable m_capCv;
    std::mutex m_capWaitMtx;

    // —— 异步采样（工作线程 BitBlt ↔ GUI 线程消费）——
    std::thread m_capThread;
    std::atomic<bool> m_capRun{false};
    mutable std::mutex m_capMtx;
    QImage m_capLatest;                    // 最新采样帧（互斥保护）
    bool m_capFresh = false;               // 存在未被 GUI 消费的新帧
    std::atomic<bool> m_capForceFresh{false};   // 重新显示后强制产出一帧（即使像素未变）
    std::atomic<bool> m_wakePending{false};     // 捕获完成 → GUI 唤醒事件合并标记
    BackdropSource::Stats m_capStats;      // 采样统计（互斥保护）
    QString m_capStatsErr;

    // —— 跟随缓存：目标矩形/自身高度未变时跳过 SetWindowPos ——
    RECT m_lastTargetRect{};
    int m_lastSelfH = -1;
    bool m_lastTargetValid = false;
    bool m_topmostApplied = false;
    int m_zReassertCountdown = 0;
};
