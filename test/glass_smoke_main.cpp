// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
// GlassRenderer 离屏冒烟测试：无可见窗口，验证
//   ①着色器资源加载 ②编译 ③链接（失败有含路径与驱动日志的完整输出，非静默）
//   ④FBO 渲染 ⑤纹理采样 / UV 对齐 / 圆角蒙版 / 模糊边界 ⑥GPU 资源释放与生命周期复用
// 退出码：0 全 PASS | 1 断言失败 | 2 无法创建 GL 上下文 | 3 无 GL 3.3 | 4 渲染器初始化失败
// 注意：本测试不假定任何环境都有 GL 3.3——上下文创建失败时以明确退出码报告，绝不崩溃。
// 输出通道：全部 printf(stdout)。Windows 下 Qt 日志在无调试器环境可能进 OutputDebugString，
// cmd 重定向捕获不到；printf 是冒烟测试唯一可靠的输出通道。
#include <QGuiApplication>
#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QPainter>
#include <QSurfaceFormat>
#include <QtGlobal>

#include <cstdio>

#include "../src/glass/GlassConfig.h"
#include "../src/glass/GlassRenderer.h"

namespace {

// 测试纹理由"外部"提供（渲染器自身不生成内容）：左绿右橙 + 白色细条纹，
// 模糊核、UV 对齐、圆角蒙版的正确性都可以用断言精确验证
QImage makeTestBackdrop(int w, int h) {
    QImage img(w, h, QImage::Format_RGBA8888);
    QPainter p(&img);
    p.fillRect(0, 0, w / 2, h, QColor(0, 180, 60));           // 左半：绿
    p.fillRect(w / 2, 0, w - w / 2, h, QColor(240, 120, 20)); // 右半：橙
    for (int x = 0; x < w; x += 16)
        p.fillRect(x, 0, 4, h, QColor(255, 255, 255, 70));    // 竖条纹：让模糊肉眼可辨
    p.end();
    return img;
}

int g_failures = 0;

void check(bool ok, const char *what) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++g_failures;
}

} // namespace

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    const int W = 320, H = 120;

    // 请求 3.3 Core；创建失败走明确退出码，不做任何"假定可用"的推断
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(fmt);

    QOffscreenSurface surface;
    surface.create();
    QOpenGLContext ctx;
    ctx.setFormat(fmt);
    if (!ctx.create() || !ctx.makeCurrent(&surface)) {
        std::printf("environment: cannot create OpenGL 3.3 context on this machine (exit 2)\n");
        return 2;
    }
    auto *F = new QOpenGLFunctions_3_3_Core;
    if (!F->initializeOpenGLFunctions()) {
        std::printf("environment: OpenGL 3.3 Core functions unavailable (exit 3)\n");
        delete F;
        return 3;
    }
    std::printf("GL_VERSION: %s\n", reinterpret_cast<const char *>(F->glGetString(GL_VERSION)));

    // ①②③ 初始化：GL 函数表 + 着色器资源加载/编译/链接（失败日志含资源路径与驱动信息）
    GlassRenderer renderer;
    if (!renderer.initialize()) {
        std::printf("renderer initialize() failed (exit 4)\n");
        delete F;
        return 4;
    }
    check(renderer.isValid(), "initialize(): GL 3.3 functions + shader load/compile/link");

    GlassConfig cfg;
    cfg.clamp();
    renderer.setConfig(cfg);
    renderer.resize(W, H);
    renderer.setBackgroundTexture(makeTestBackdrop(W, H));

    // 渲染目标：自建 320x120 FBO（离屏表面无可用默认帧缓冲）
    GLuint fbo = 0, tex = 0;
    F->glGenFramebuffers(1, &fbo);
    F->glGenTextures(1, &tex);
    F->glBindTexture(GL_TEXTURE_2D, tex);
    F->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    F->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    F->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    F->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    check(F->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE,
          "target FBO complete");

    // ④⑤ FBO 渲染 + 读回断言
    F->glViewport(0, 0, W, H);
    F->glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    F->glClear(GL_COLOR_BUFFER_BIT);

    const QRectF glass(60.0, 30.0, 200.0, 60.0);   // GL 坐标（原点左下）
    renderer.render(glass);
    check(F->glGetError() == GL_NO_ERROR,
          "render(): FBO pass sequence leaves GL_NO_ERROR");

    QImage img(W, H, QImage::Format_RGBA8888);
    F->glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, img.bits());
    // glReadPixels 的缓冲 row 0 = GL 底行(y=0)；QImage row 0 = 缓冲 row 0，
    // 因此按 GL 坐标取值直接用行号 y 即可，无需翻转。
    // 断言一律直接读缓冲字节（RGBA8888 逐字节），不经 QColor/pixel 中间层，
    // 避免任何格式转换对 alpha 的二次解释；PNG 证据保存时才做视觉翻转。
    auto px = [&img](int x, int y) {
        const uchar *b = img.constBits() + qsizetype(y) * img.bytesPerLine() + x * 4;
        return QColor(int(b[0]), int(b[1]), int(b[2]), int(b[3]));
    };

    const QColor outside  = px(20, 15);
    const QColor left     = px(100, 60);
    const QColor right    = px(220, 60);
    const QColor boundary = px(158, 60);
    const QColor corner   = px(64, 34);

    check(outside.alpha() == 0,
          "sampling/mask: pixel outside glass rect is transparent");
    check(left.alpha() > 180 && left.green() > left.red() && left.green() > left.blue(),
          "glass body left of backdrop boundary shows blurred green backdrop");
    check(right.alpha() > 180 && right.red() > right.green(),
          "glass body right of backdrop boundary shows blurred orange backdrop");
    check(boundary.red() > left.red() + 15 && boundary.green() < left.green() - 15,
          "blur kernel spans backdrop color boundary (left/right blend inside glass)");
    check(corner.alpha() < 80,
          "rounded corner SDF mask cuts alpha outside corner radius");
    std::printf("pixels: outside a=%d | left(%d,%d,%d,%d) | right(%d,%d,%d,%d) | "
                "boundary(%d,%d,%d,%d) | corner a=%d\n",
                outside.alpha(), left.red(), left.green(), left.blue(), left.alpha(),
                right.red(), right.green(), right.blue(), right.alpha(),
                boundary.red(), boundary.green(), boundary.blue(), boundary.alpha(),
                corner.alpha());

    // 留证据：摆正方向存 PNG（test/ 下，D 盘）
    const QString pngPath = QStringLiteral("D:/WGR-ScreenInk/test/glass_smoke_out.png");
    if (img.mirrored(false, true).save(pngPath))
        std::printf("evidence saved: %s\n", qUtf8Printable(pngPath));
    else
        std::printf("evidence PNG save failed: %s\n", qUtf8Printable(pngPath));

    // ⑥ GPU 资源释放 + 生命周期复用
    renderer.release();
    check(!renderer.isValid(), "release(): renderer becomes invalid");
    check(F->glGetError() == GL_NO_ERROR, "release(): GL_NO_ERROR (GPU resources freed)");
    renderer.render(glass);   // 释放后再 render：必须安全跳过（无崩溃、无 GL 调用）
    check(F->glGetError() == GL_NO_ERROR, "render() after release() is a safe no-op");
    check(renderer.initialize(), "re-initialize() after release() (lifecycle reuse)");
    renderer.release();

    F->glDeleteFramebuffers(1, &fbo);
    F->glDeleteTextures(1, &tex);
    delete F;

    std::printf("smoke result: %s (%d failure(s))\n",
                g_failures == 0 ? "ALL PASS" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
