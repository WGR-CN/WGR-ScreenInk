#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
// 独立液态玻璃渲染器（阶段一：无桌面捕获、无窗口依赖、不接入 Toolbar/Overlay/MainWindow）。
//
// 管线：背景纹理 → 降采样 → 水平/垂直高斯 ping-pong（FBO）
//       → 合成 pass（圆角 SDF 折射 + RGB 色散 + 白雾/饱和度 + 顶边高光 + 圆角蒙版）。
//
// 设计边界：
//   - 不继承 QObject、不持有窗口：宿主保证调用时 GL 上下文 current；
//   - 尺寸单位 = 帧缓冲物理像素；玻璃矩形用 GL 坐标（原点左下）；
//   - 背景纹理由外部提供（QImage 或 GLuint 句柄）；本阶段无捕获，测试程序喂测试纹理；
//   - 不清屏、不改变调用方的帧缓冲绑定与视口（进入时保存、退出时还原）。
//
// 对外接口：initialize / resize / setConfig / setBackgroundTexture / render / release
#include <QImage>
#include <QRectF>
#include <QVector>
#include <QOpenGLFunctions_3_3_Core>
#include "GlassConfig.h"

class GlassShaderManager;

// UI-4：一帧内可合成多个互不重叠的圆角玻璃区域（工具栏 pill、弹层、页码 chip）。
// rectGL 与 radius 均为帧缓冲物理像素，坐标原点左下（与 GL 一致）。
struct GlassRegion {
    QRectF rectGL;
    float radius = -1.0f;   // <0 使用 GlassConfig::cornerRadius
    float opacity = 1.0f;   // 与 GlassConfig::opacity 相乘
};

class GlassRenderer {
public:
    GlassRenderer() = default;
    // 析构不做任何 GL 调用（上下文可能已销毁）：资源回收请显式 release()，
    // 未释放的 GPU 对象由上下文析构兜底回收
    ~GlassRenderer();

    // GL 上下文 current 时调用：创建 3.3 Core 函数表、从 QRC 加载并编译链接着色器、
    // 创建常驻 VAO/VBO 与背景纹理对象。
    // 上下文不支持 OpenGL 3.3 Core 时返回 false（qWarning 记录，不静默、不崩溃）。
    bool initialize();

    bool isValid() const { return m_ok; }

    // 窗口/帧缓冲尺寸（物理像素）。玻璃矩形与背景纹理 UV 均按此解释。
    void resize(int widthPx, int heightPx);

    void setConfig(const GlassConfig &cfg);   // 内部钳制；降采样变化会在下一帧触发模糊 FBO 重建
    const GlassConfig &config() const { return m_cfg; }

    // 背景纹理（外部提供）：整窗对齐，与窗口尺寸不一致时按 UV 拉伸映射。
    // Qt 图像原点在左上，内部垂直翻转为 GL 左下原点。调用时上下文须 current。
    void setBackgroundTexture(const QImage &image);

    // 预留接口：外部 GL 纹理句柄（如后续捕获桥接）。渲染器不取得所有权、不删除该纹理。
    void setBackgroundTexture(GLuint texture, int width, int height);

    void clearBackgroundTexture();

    // 渲染一帧玻璃到"当前绑定的帧缓冲"。glassRectGL：GL 坐标（原点左下），物理像素。
    // 无背景纹理时安全跳过（记一次日志）。
    void render(const QRectF &glassRectGL);

    // UI-4 多区域合成：模糊 pass 只执行一次，随后按区域分别执行玻璃合成。
    void renderRegions(const QVector<GlassRegion> &regions);

    // 最近一帧是否实际执行了合成（诊断/自测用）
    int lastRegionCount() const { return m_lastRegionCount; }

    // UI-4.1 阶段耗时（指数滑动平均，ms）与缓存/复用计数（诊断/性能报告用）
    double uploadMsAvg() const { return m_uploadMsAvg; }
    double blurMsAvg() const { return m_blurMsAvg; }
    double compositeMsAvg() const { return m_compositeMsAvg; }
    quint64 uploadCount() const { return m_uploadCount; }
    quint64 blurRunCount() const { return m_blurRunCount; }
    quint64 blurReuseCount() const { return m_blurReuseCount; }
    quint64 compositeRunCount() const { return m_compositeRunCount; }
    quint64 fboRebuildCount() const { return m_fboRebuildCount; }

    // 释放全部 GL 资源（需上下文 current）。之后可重新 initialize() 复用。
    void release();

private:
    void ensureFbos();
    bool uploadBackdrop();
    void drawQuad();

    QOpenGLFunctions_3_3_Core *m_gl = nullptr;   // initialize() 创建，release() 释放
    bool m_ok = false;
    GlassConfig m_cfg;
    int m_w = 0;
    int m_h = 0;

    GLuint m_backdropTex = 0;     // 背景纹理（自有或外部句柄）
    bool m_backdropExternal = false;   // true = 外部句柄，release/clear 不删除
    int m_backdropW = 0;
    int m_backdropH = 0;
    bool m_backdropDirty = false;
    bool m_backdropFlipY = false;      // 背景纹理为 Qt 顶部原点（上传时未翻转），模糊采样翻转 Y
    QImage m_pendingBackdrop;     // QImage 模式待上传的图像

    GLuint m_fboA = 0, m_texA = 0;   // 模糊 ping
    GLuint m_fboB = 0, m_texB = 0;   // 模糊 pong（合成 pass 输入）
    int m_fboW = 0, m_fboH = 0;
    bool m_blurValid = false;        // 模糊 FBO(B) 是否与当前背景纹理/配置/尺寸一致

    GLuint m_vao = 0;
    GLuint m_vbo = 0;

    GlassShaderManager *m_shaders = nullptr;
    float m_sigmaSteps = 1.0f;    // 模糊 sigma（步长单位），由 blurRadius/downsample 推导
    int m_lastRegionCount = 0;

    double m_uploadMsAvg = 0.0;
    double m_blurMsAvg = 0.0;
    double m_compositeMsAvg = 0.0;
    quint64 m_uploadCount = 0;
    quint64 m_blurRunCount = 0;
    quint64 m_blurReuseCount = 0;
    quint64 m_compositeRunCount = 0;
    quint64 m_fboRebuildCount = 0;
};
