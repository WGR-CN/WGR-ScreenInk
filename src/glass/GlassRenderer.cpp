// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "GlassRenderer.h"

#include "GlassShaderManager.h"

#include <QElapsedTimer>
#include <QOpenGLShaderProgram>
#include <QVector2D>
#include <QVector4D>
#include <QtGlobal>

namespace {

// 全屏四边形（三角形带）：位置(2) + UV(2)
constexpr GLfloat kQuadVerts[16] = {
    -1.0f, -1.0f, 0.0f, 0.0f,
     1.0f, -1.0f, 1.0f, 0.0f,
    -1.0f,  1.0f, 0.0f, 1.0f,
     1.0f,  1.0f, 1.0f, 1.0f,
};

constexpr char kProgBlur[] = "glass.blur";
constexpr char kProgComposite[] = "glass.composite";
constexpr char kVertPath[] = ":/glass/shaders/glass_quad.vert";
constexpr char kBlurFragPath[] = ":/glass/shaders/glass_blur.frag";
constexpr char kCompositeFragPath[] = ":/glass/shaders/glass_composite.frag";

} // namespace

GlassRenderer::~GlassRenderer() {
    // 刻意不做 GL 调用：上下文可能已销毁。显式 release() 负责资源回收；
    // 未回收的 GPU 对象由 Qt 上下文析构兜底
    delete m_shaders;
    m_shaders = nullptr;
    delete m_gl;
    m_gl = nullptr;
    m_ok = false;
}

bool GlassRenderer::initialize() {
    release();   // 幂等：重复 initialize 先清旧资源（同一上下文场景）

    m_gl = new QOpenGLFunctions_3_3_Core;
    if (!m_gl->initializeOpenGLFunctions()) {
        qWarning("[GlassRenderer] OpenGL 3.3 Core unavailable on this context, renderer invalid");
        delete m_gl;
        m_gl = nullptr;
        return false;
    }

    m_shaders = new GlassShaderManager;
    m_shaders->registerProgram(QLatin1String(kProgBlur), QLatin1String(kVertPath),
                               QLatin1String(kBlurFragPath));
    m_shaders->registerProgram(QLatin1String(kProgComposite), QLatin1String(kVertPath),
                               QLatin1String(kCompositeFragPath));
    // 编译/链接失败时 manager 已输出含资源路径与驱动日志的 qWarning，这里不再静默通过
    if (!m_shaders->program(QLatin1String(kProgBlur))
        || !m_shaders->program(QLatin1String(kProgComposite))) {
        qWarning("[GlassRenderer] shader programs failed to build (see [GlassShader] logs above)");
        release();
        return false;
    }

    m_gl->glGenVertexArrays(1, &m_vao);
    m_gl->glGenBuffers(1, &m_vbo);
    m_gl->glBindVertexArray(m_vao);
    m_gl->glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    m_gl->glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVerts), kQuadVerts, GL_STATIC_DRAW);
    m_gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat),
                                reinterpret_cast<const void *>(0));
    m_gl->glEnableVertexAttribArray(0);
    m_gl->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat),
                                reinterpret_cast<const void *>(2 * sizeof(GLfloat)));
    m_gl->glEnableVertexAttribArray(1);
    m_gl->glBindVertexArray(0);
    m_gl->glBindBuffer(GL_ARRAY_BUFFER, 0);

    m_gl->glGenTextures(1, &m_backdropTex);
    m_gl->glBindTexture(GL_TEXTURE_2D, m_backdropTex);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    m_gl->glBindTexture(GL_TEXTURE_2D, 0);

    m_ok = true;
    return true;
}

void GlassRenderer::release() {
    if (m_gl) {
        if (m_vbo) { m_gl->glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
        if (m_vao) { m_gl->glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
        if (m_backdropTex && !m_backdropExternal) {
            m_gl->glDeleteTextures(1, &m_backdropTex);
        }
        m_backdropTex = 0;
        m_backdropExternal = false;
        if (m_fboA) { m_gl->glDeleteFramebuffers(1, &m_fboA); m_fboA = 0; }
        if (m_texA) { m_gl->glDeleteTextures(1, &m_texA); m_texA = 0; }
        if (m_fboB) { m_gl->glDeleteFramebuffers(1, &m_fboB); m_fboB = 0; }
        if (m_texB) { m_gl->glDeleteTextures(1, &m_texB); m_texB = 0; }
    }
    delete m_shaders;
    m_shaders = nullptr;
    delete m_gl;
    m_gl = nullptr;
    m_ok = false;
    m_w = m_h = 0;
    m_fboW = m_fboH = 0;
    m_backdropW = m_backdropH = 0;
    m_backdropDirty = false;
    m_backdropFlipY = false;
    m_blurValid = false;
    m_pendingBackdrop = QImage();
    m_uploadMsAvg = m_blurMsAvg = m_compositeMsAvg = 0.0;
    m_uploadCount = m_blurRunCount = m_blurReuseCount = 0;
    m_compositeRunCount = 0;
    m_fboRebuildCount = 0;
    m_lastRegionCount = 0;
}

void GlassRenderer::resize(int widthPx, int heightPx) {
    const int nw = widthPx > 0 ? widthPx : 0;
    const int nh = heightPx > 0 ? heightPx : 0;
    if (nw == m_w && nh == m_h)
        return;
    m_w = nw;
    m_h = nh;
    m_blurValid = false;   // 模糊 FBO 尺寸随窗口变化，下一帧重建
}

void GlassRenderer::setConfig(const GlassConfig &cfg) {
    m_cfg = cfg;
    m_cfg.clamp();
    const int half = m_cfg.blurSteps / 2;
    const float sigma = m_cfg.blurRadius * m_cfg.downsample / 2.5f;
    m_sigmaSteps = qBound(0.35f, sigma, float(half) * 0.85f);
    m_fboW = 0;   // 触发 ensureFbos 下一帧按新 downsample 重建
    m_blurValid = false;
}

void GlassRenderer::setBackgroundTexture(const QImage &image) {
    m_pendingBackdrop = image;
    m_backdropExternal = false;
    m_backdropDirty = true;
}

void GlassRenderer::setBackgroundTexture(GLuint texture, int width, int height) {
    if (m_backdropTex && !m_backdropExternal && m_gl)
        m_gl->glDeleteTextures(1, &m_backdropTex);   // 换回外部句柄前清掉自有纹理
    m_backdropTex = texture;
    m_backdropExternal = true;
    m_backdropW = width;
    m_backdropH = height;
    m_backdropDirty = false;
    m_backdropFlipY = false;   // 外部 GL 纹理约定为 GL 左下原点，不翻转
    m_blurValid = false;
    m_pendingBackdrop = QImage();
}

void GlassRenderer::clearBackgroundTexture() {
    if (m_backdropTex && !m_backdropExternal && m_gl)
        m_gl->glDeleteTextures(1, &m_backdropTex);
    m_backdropTex = 0;
    m_backdropExternal = false;
    m_backdropW = m_backdropH = 0;
    m_backdropDirty = false;
    m_backdropFlipY = false;
    m_blurValid = false;
    m_pendingBackdrop = QImage();
}

void GlassRenderer::ensureFbos() {
    if (!m_gl) return;
    const int targetW = qMax(int(float(m_w) * m_cfg.downsample + 0.5f), 1);
    const int targetH = qMax(int(float(m_h) * m_cfg.downsample + 0.5f), 1);
    if (m_fboW == targetW && m_fboH == targetH && m_fboA && m_texA && m_fboB && m_texB)
        return;   // 无需重建：不触碰任何 GL 状态

    GLint savedFb = 0;
    m_gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &savedFb);

    if (m_fboA) m_gl->glDeleteFramebuffers(1, &m_fboA);
    if (m_texA) m_gl->glDeleteTextures(1, &m_texA);
    if (m_fboB) m_gl->glDeleteFramebuffers(1, &m_fboB);
    if (m_texB) m_gl->glDeleteTextures(1, &m_texB);

    GLuint tex[2] = {0, 0};
    GLuint fbo[2] = {0, 0};
    m_gl->glGenTextures(2, tex);
    m_gl->glGenFramebuffers(2, fbo);
    for (int i = 0; i < 2; ++i) {
        m_gl->glBindTexture(GL_TEXTURE_2D, tex[i]);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, targetW, targetH, 0, GL_RGBA,
                           GL_UNSIGNED_BYTE, nullptr);
        m_gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
        m_gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                     tex[i], 0);
        if (m_gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            qWarning("[GlassRenderer] blur FBO %d incomplete (%dx%d)", i, targetW, targetH);
            m_ok = false;
        }
    }
    m_gl->glBindFramebuffer(GL_FRAMEBUFFER, savedFb);   // 恢复进入时的绑定，不越权
    m_gl->glBindTexture(GL_TEXTURE_2D, 0);
    m_texA = tex[0];
    m_fboA = fbo[0];
    m_texB = tex[1];
    m_fboB = fbo[1];
    m_fboW = targetW;
    m_fboH = targetH;
    m_blurValid = false;   // 新 FBO 内容未定义，必须重算模糊
    ++m_fboRebuildCount;
}

bool GlassRenderer::uploadBackdrop() {
    if (m_backdropExternal || !m_backdropDirty || m_pendingBackdrop.isNull() || !m_gl)
        return false;
    // UI-4.1：避免每帧 convertToFormat + mirrored 的 CPU 拷贝。
    // Format_RGB32 / Format_ARGB32 在小端内存布局即 BGRA，直接以 GL_BGRA 上传，
    // 顶部向下的行序由模糊 shader 的 uFlipY 处理。
    QImage img = m_pendingBackdrop;   // 隐式共享，仅当格式不兼容时才真正转换
    GLenum glFormat = GL_BGRA;
    if (img.format() != QImage::Format_RGB32
        && img.format() != QImage::Format_ARGB32
        && img.format() != QImage::Format_ARGB32_Premultiplied) {
        img = img.convertToFormat(QImage::Format_RGBA8888);
        glFormat = GL_RGBA;
    }
    m_gl->glBindTexture(GL_TEXTURE_2D, m_backdropTex);
    m_gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    m_gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, img.bytesPerLine() / 4);
    if (img.width() != m_backdropW || img.height() != m_backdropH) {
        m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width(), img.height(), 0, glFormat,
                           GL_UNSIGNED_BYTE, img.constBits());
        m_backdropW = img.width();
        m_backdropH = img.height();
    } else {
        m_gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, img.width(), img.height(), glFormat,
                              GL_UNSIGNED_BYTE, img.constBits());
    }
    m_gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    m_gl->glBindTexture(GL_TEXTURE_2D, 0);
    m_backdropFlipY = true;
    m_backdropDirty = false;
    m_blurValid = false;   // 新背景帧：必须重算模糊
    ++m_uploadCount;
    m_pendingBackdrop = QImage();
    return true;
}

void GlassRenderer::drawQuad() {
    m_gl->glBindVertexArray(m_vao);
    m_gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    m_gl->glBindVertexArray(0);
}

void GlassRenderer::render(const QRectF &glassRectGL) {
    renderRegions({GlassRegion{glassRectGL, -1.0f, 1.0f}});
}

void GlassRenderer::renderRegions(const QVector<GlassRegion> &regions) {
    m_lastRegionCount = 0;
    if (!m_ok || !m_cfg.enabled || m_w <= 0 || m_h <= 0 || !m_gl)
        return;
    if (m_backdropTex == 0) {
        static bool warnedNoBackdrop = false;
        if (!warnedNoBackdrop) {
            qWarning("[GlassRenderer] render skipped: no background texture set");
            warnedNoBackdrop = true;
        }
        return;
    }
    if (regions.isEmpty())
        return;

    auto *F = m_gl;
    // 入口先保存调用方全部相关状态：帧缓冲 / 视口 / 活动纹理单元 / unit0 纹理 /
    // 混合开关与系数 / 深度开关。渲染结束后单一出口恢复，不越权改状态。
    GLint savedFb = 0, savedVp[4] = {0, 0, 0, 0}, savedTex = 0, savedUnit = GL_TEXTURE0;
    GLint blendSrcRgb = 0, blendDstRgb = 0, blendSrcA = 0, blendDstA = 0;
    GLboolean blendOn = GL_FALSE, depthOn = GL_FALSE;
    F->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &savedFb);
    F->glGetIntegerv(GL_VIEWPORT, savedVp);
    F->glGetIntegerv(GL_ACTIVE_TEXTURE, &savedUnit);
    F->glActiveTexture(GL_TEXTURE0);
    F->glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTex);
    blendOn = F->glIsEnabled(GL_BLEND);
    F->glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb);
    F->glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
    F->glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcA);
    F->glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstA);
    depthOn = F->glIsEnabled(GL_DEPTH_TEST);

    QElapsedTimer stage;
    stage.start();
    auto ema = [](double &avg, double v) { avg += (v - avg) * 0.1; };

    do {
        ensureFbos();       // 自保存/恢复绑定，不再重置为 0
        if (uploadBackdrop()) {
            ema(m_uploadMsAvg, double(stage.nsecsElapsed()) / 1e6);
        }
        stage.restart();
        if (!m_ok || m_backdropW == 0 || m_fboA == 0)
            break;

        auto *blur = m_shaders->program(QLatin1String(kProgBlur));
        auto *comp = m_shaders->program(QLatin1String(kProgComposite));
        if (!blur || !comp)
            break;

        F->glDisable(GL_DEPTH_TEST);
        F->glDisable(GL_BLEND);

        if (!m_blurValid) {
            // Pass 1：水平高斯（背景全分辨率 → 降采样 FBO A）
            F->glBindFramebuffer(GL_FRAMEBUFFER, m_fboA);
            F->glViewport(0, 0, m_fboW, m_fboH);
            blur->bind();
            blur->setUniformValue("uTex", 0);
            blur->setUniformValue("uDir", QVector2D(1.0f / float(m_fboW), 0.0f));
            blur->setUniformValue("uSigma", m_sigmaSteps);
            blur->setUniformValue("uSteps", m_cfg.blurSteps);
            blur->setUniformValue("uFlipY", m_backdropFlipY ? 1 : 0);
            F->glActiveTexture(GL_TEXTURE0);
            F->glBindTexture(GL_TEXTURE_2D, m_backdropTex);
            drawQuad();
            blur->release();

            // Pass 2：垂直高斯（FBO A → FBO B）
            F->glBindFramebuffer(GL_FRAMEBUFFER, m_fboB);
            F->glViewport(0, 0, m_fboW, m_fboH);
            blur->bind();
            blur->setUniformValue("uTex", 0);
            blur->setUniformValue("uDir", QVector2D(0.0f, 1.0f / float(m_fboH)));
            blur->setUniformValue("uSigma", m_sigmaSteps);
            blur->setUniformValue("uSteps", m_cfg.blurSteps);
            blur->setUniformValue("uFlipY", 0);
            F->glBindTexture(GL_TEXTURE_2D, m_texA);
            drawQuad();
            blur->release();
            m_blurValid = true;
            ++m_blurRunCount;
        } else {
            // 背景/配置/FBO 均未变化：复用上一帧模糊结果，跳过水平+垂直模糊
            ++m_blurReuseCount;
        }
        ema(m_blurMsAvg, double(stage.nsecsElapsed()) / 1e6);
        stage.restart();

        // Pass 3：合成（折射 + 色散 + 高光 + 圆角蒙版）→ 调用方帧缓冲。
        // 模糊纹理只算一次，逐个区域做合成 pass（区域间互不重叠）。
        F->glBindFramebuffer(GL_FRAMEBUFFER, savedFb);
        F->glViewport(savedVp[0], savedVp[1], savedVp[2], savedVp[3]);
        if (!comp->bind())
            qWarning("[GlassRenderer] composite program bind() failed");
        comp->setUniformValue("uBlurred", 0);
        comp->setUniformValue("uWin", QVector2D(float(m_w), float(m_h)));
        comp->setUniformValue("uFeather", m_cfg.edgeFeather);
        comp->setUniformValue("uRefraction", m_cfg.refraction);
        comp->setUniformValue("uRefrWidth", m_cfg.refractionWidth);
        comp->setUniformValue("uDispersion", m_cfg.dispersion);
        comp->setUniformValue("uTint", QVector4D(m_cfg.tintR, m_cfg.tintG, m_cfg.tintB, m_cfg.tintA));
        comp->setUniformValue("uSaturation", m_cfg.saturation);
        comp->setUniformValue("uBrightness", m_cfg.brightness);
        comp->setUniformValue("uSpecWidth", m_cfg.specularWidth);
        comp->setUniformValue("uSpecStrength", m_cfg.specularStrength);
        comp->setUniformValue("uRim", m_cfg.rimStrength);
        F->glActiveTexture(GL_TEXTURE0);
        F->glBindTexture(GL_TEXTURE_2D, m_texB);
        F->glEnable(GL_BLEND);
        // 输出"预乘色 + 直 alpha"：FBO 里 rgb*alpha、a=alpha，正好符合 QOpenGLWidget 上屏的预乘约定
        F->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        for (const GlassRegion &r : regions) {
            if (r.rectGL.width() <= 0.0 || r.rectGL.height() <= 0.0)
                continue;
            comp->setUniformValue("uRect",
                                  QVector4D(float(r.rectGL.x()), float(r.rectGL.y()),
                                            float(r.rectGL.width()), float(r.rectGL.height())));
            comp->setUniformValue("uRadius",
                                  r.radius >= 0.0f ? r.radius : m_cfg.cornerRadius);
            comp->setUniformValue("uOpacity", m_cfg.opacity * r.opacity);
            drawQuad();
            ++m_lastRegionCount;
        }
        comp->release();
        ema(m_compositeMsAvg, double(stage.nsecsElapsed()) / 1e6);
        ++m_compositeRunCount;
    } while (false);

    // 单一出口：完整恢复调用方状态
    F->glBindFramebuffer(GL_FRAMEBUFFER, savedFb);
    F->glViewport(savedVp[0], savedVp[1], savedVp[2], savedVp[3]);
    F->glActiveTexture(GLenum(savedUnit));
    F->glBindTexture(GL_TEXTURE_2D, savedTex);
    if (blendOn)
        F->glEnable(GL_BLEND);
    else
        F->glDisable(GL_BLEND);
    F->glBlendFuncSeparate(GLenum(blendSrcRgb), GLenum(blendDstRgb),
                           GLenum(blendSrcA), GLenum(blendDstA));
    if (depthOn)
        F->glEnable(GL_DEPTH_TEST);
    else
        F->glDisable(GL_DEPTH_TEST);
}
