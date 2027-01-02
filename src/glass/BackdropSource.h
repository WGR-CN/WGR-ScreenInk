#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
// 桌面背景采样器（Phase 2）：GDI BitBlt 抓取玻璃窗口后方桌面的物理像素区域。
//
// 设计边界：
//   - 只采样玻璃窗口覆盖的区域：DIB 按需重建、逐帧复用，不逐帧分配 GDI 资源；
//   - DPI / 多显示器：Qt6 进程为 Per-Monitor v2 感知，GetDC(NULL) 覆盖整个虚拟桌面，
//     采样坐标一律使用物理像素（虚拟桌面坐标，副屏可为负值）；调用方负责把窗口
//     几何换算成物理像素（GetWindowRect 在 Per-Monitor v2 下返回物理像素）；
//   - 自身排除：由 GlassBackdropWindow 设置（Win10 2004+ 用 WDA_EXCLUDEFROMCAPTURE，
//     Win10 1709+ 用 WCA_EXCLUDED_FROM_DDA 从 DXGI Desktop Duplication 排除）。
//     该机制在 GDI BitBlt 路径下的实际效果只有三种可能：正确排除 / 黑块 / 自捕获递归，
//     本类不做任何假定，只如实上报采样结果与耗时，由独立探测程序判定；
//   - 输出 QImage(Format_RGB32) 深拷贝：GDI 32bpp DIB 内存布局 B,G,R,X 与
//     QImage::Format_RGB32 逐字节一致（小端）；上传 GlassRenderer 时由其内部的
//     convertToFormat(Format_RGBA8888) 完成格式转换与垂直翻转，无需本类处理。
//
// 线程：仅 GUI 线程使用。非 QObject 纯 C++ 类，不依赖任何窗口/业务代码。
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <QByteArray>
#include <QImage>
#include <QPoint>
#include <QString>
#include <QtGlobal>

struct BackdropDxgi;

class BackdropSource {
public:
    BackdropSource();
    ~BackdropSource();
    BackdropSource(const BackdropSource &) = delete;
    BackdropSource &operator=(const BackdropSource &) = delete;

    // 采样输出尺寸（物理像素）。与当前 DIB 不一致时重建；失败写入 stats.lastError。
    bool ensureSize(int widthPx, int heightPx);

    // 采样以 screenPosPhys 为左上角、尺寸为当前输出大小的屏幕区域。
    // 返回 false 时 stats.lastError 携带原因；成功时 out 为深拷贝。
    // changed 非空时做帧间差异检测：DIB 像素与上一帧完全一致则跳过 QImage 拷贝，
    // 置 *changed=false（out 保持不变）；changed 为空时保持旧行为（始终拷贝并视为变化）。
    bool grab(const QPoint &screenPosPhys, QImage &out);
    bool grab(const QPoint &screenPosPhys, QImage &out, bool *changed);

    // UI-4 隔离验证专用：目标 HWND 非空时从该窗口 DC 采样（GetWindowDC+BitBlt），
    // 采样坐标仍为屏幕物理坐标，内部换算成相对目标窗口的偏移。
    // 生产路径保持空 HWND（屏幕 DC），此入口仅为隐藏隔离桌面（无 DWM 屏幕输出）验证用。
    void setWindowCaptureTarget(HWND hwnd) { m_windowTarget = hwnd; }
    HWND windowCaptureTarget() const { return m_windowTarget; }

    // BitBlt 是否附加 CAPTUREBLT 标志。默认 false（生产路径）：
    //   false → SRCCOPY 纯拷贝，分层窗口（透明顶层 Qt 窗口）不进入捕获（Win10/11 实测）；
    //   true  → 分层窗口进入捕获，用于验证 WDA_EXCLUDEFROMCAPTURE 的真实过滤效果。
    void setIncludeLayered(bool on) { m_includeLayered = on; }
    bool includeLayered() const { return m_includeLayered; }

    // 是否允许屏幕路径使用 DXGI Desktop Duplication。默认 true；
    // 同一输出仅允许一个 Desktop Duplication 会话，辅助采样器/探针/截图器应关闭，
    // 避免与主玻璃采样线程争抢导致 DuplicateOutput 失败告警。
    void setAllowDxgi(bool on) { m_allowDxgi = on; }
    bool allowDxgi() const { return m_allowDxgi; }

    struct Stats {
        bool lastOk = false;
        QString lastError;
        double lastSampleMs = 0.0;    // 最近一次 BitBlt/复制耗时
        double avgSampleMs = 0.0;     // 指数滑动平均（alpha=0.1）
        quint64 sampleCount = 0;
        quint64 changedCount = 0;     // 与上一帧像素不同的采样次数（跳过空闲去重）
        quint64 unchangedCount = 0;   // 像素完全一致、被去重复用的采样次数
        bool lastChanged = false;
        int w = 0, h = 0;
        bool windowCapture = false;   // 最近一次采样走窗口 DC（隔离验证路径）
        bool dxgiDuplication = false; // 生产屏幕路径是否使用 DXGI Desktop Duplication
        QString backend;              // gdi-window / gdi-screen / dxgi-duplication / dxgi-fallback-...
        QString fallbackReason;       // DXGI 不可用/丢失时的原因记录（回退 GDI 屏幕 DC）
    };
    const Stats &stats() const { return m_stats; }

    void release();

private:
    void fail(const QString &msg);
    void releaseGdi();
    bool grabDxgi(const QPoint &screenPosPhys, QImage &out, bool *changed);
    bool ensureDxgi(const QPoint &screenPosPhys);
    void releaseDxgi();

    HBITMAP m_dib = nullptr;
    HDC m_memDc = nullptr;
    HGDIOBJ m_oldBmp = nullptr;
    void *m_bits = nullptr;
    int m_w = 0, m_h = 0, m_stride = 0;
    bool m_includeLayered = false;
    bool m_allowDxgi = true;
    HWND m_windowTarget = nullptr;
    QString m_lastLoggedError;
    QByteArray m_prevBits;   // 上一帧像素，用于无变化背景跳过拷贝/上传/模糊
    Stats m_stats;
    LARGE_INTEGER m_freq{};
    BackdropDxgi *m_dxgi = nullptr;   // DXGI Desktop Duplication 状态（仅屏幕路径懒初始化）
    bool m_dxgiTried = false;
};
