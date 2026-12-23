#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
// 着色器管理模块：从 Qt 资源系统（QRC）加载 .vert/.frag，编译、链接、缓存。
// 约束：
//   - 所有调用必须发生在 GL 上下文 current 的线程；
//   - 失败绝不静默：qWarning 输出着色器资源路径 + 驱动编译/链接日志；
//   - 编译失败的 program 缓存为 nullptr，避免每帧重复编译失败刷屏日志。
#include <QHash>
#include <QString>
class QOpenGLShaderProgram;

class GlassShaderManager {
public:
    ~GlassShaderManager();

    // 注册一个命名 program 的着色器资源路径（Qt Resource 路径，如 ":/glass/shaders/glass_blur.frag"）。
    // 同名重复注册会丢弃旧缓存，下次 program() 重新编译。
    void registerProgram(const QString &name, const QString &vertexResourcePath,
                         const QString &fragmentResourcePath);

    // 惰性编译 + 链接并缓存；成功返回 program，失败返回 nullptr（首次失败记完整日志，不重试）。
    QOpenGLShaderProgram *program(const QString &name);

    bool contains(const QString &name) const { return m_sources.contains(name); }

private:
    struct Source {
        QString vertexPath;
        QString fragmentPath;
    };
    QHash<QString, Source> m_sources;
    QHash<QString, QOpenGLShaderProgram *> m_programs;
};
