// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "GlassShaderManager.h"

#include <QFile>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QtGlobal>

#include <cstdio>

namespace {

// 从 Qt 资源系统读取着色器源码；失败时把原因写入 err（调用方负责记日志，绝不静默）
QByteArray loadShaderResource(const QString &path, QString &err) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        err = QStringLiteral("cannot open shader resource: %1").arg(path);
        return QByteArray();
    }
    const QByteArray data = f.readAll();
    if (data.trimmed().isEmpty()) {
        err = QStringLiteral("shader resource is empty: %1").arg(path);
        return QByteArray();
    }
    return data;
}

} // namespace

GlassShaderManager::~GlassShaderManager() {
    // delete nullptr 安全；program 析构在上下文仍可用时最稳妥，
    // 上下文先行销毁时 Qt 的共享资源守卫会在上下文析构时兜底回收
    for (auto it = m_programs.begin(); it != m_programs.end(); ++it)
        delete it.value();
    m_programs.clear();
}

void GlassShaderManager::registerProgram(const QString &name, const QString &vertexResourcePath,
                                         const QString &fragmentResourcePath) {
    m_sources.insert(name, Source{vertexResourcePath, fragmentResourcePath});
    if (m_programs.contains(name)) {
        delete m_programs.value(name);
        m_programs.remove(name);
    }
}

QOpenGLShaderProgram *GlassShaderManager::program(const QString &name) {
    if (m_programs.contains(name))
        return m_programs.value(name);   // 失败缓存为 nullptr：不重试（首次已记日志）

    const Source src = m_sources.value(name);
    if (src.vertexPath.isEmpty()) {
        qWarning().noquote() << "[GlassShader]" << name << "not registered";
        m_programs.insert(name, nullptr);
        return nullptr;
    }

    QString err;
    const QByteArray vs = loadShaderResource(src.vertexPath, err);
    if (vs.isEmpty()) {
        qWarning().noquote() << "[GlassShader]" << name << ":" << err;
        m_programs.insert(name, nullptr);
        return nullptr;
    }
    const QByteArray fs = loadShaderResource(src.fragmentPath, err);
    if (fs.isEmpty()) {
        qWarning().noquote() << "[GlassShader]" << name << ":" << err;
        m_programs.insert(name, nullptr);
        return nullptr;
    }

    auto *p = new QOpenGLShaderProgram;
    if (!p->addShaderFromSourceCode(QOpenGLShader::Vertex, vs)) {
        qWarning().noquote() << "[GlassShader]" << name << "vertex shader compile failed ["
                             << src.vertexPath << "]:" << p->log();
        delete p;
        m_programs.insert(name, nullptr);
        return nullptr;
    }
    if (!p->addShaderFromSourceCode(QOpenGLShader::Fragment, fs)) {
        qWarning().noquote() << "[GlassShader]" << name << "fragment shader compile failed ["
                             << src.fragmentPath << "]:" << p->log();
        delete p;
        m_programs.insert(name, nullptr);
        return nullptr;
    }
    if (!p->link()) {
        qWarning().noquote() << "[GlassShader]" << name << "link failed [" << src.vertexPath
                             << " + " << src.fragmentPath << "]:" << p->log();
        delete p;
        m_programs.insert(name, nullptr);
        return nullptr;
    }
    m_programs.insert(name, p);

    // 链接成功后的诊断：列出驱动报告的全部活跃 uniform（名称+位置），
    // 用于核对渲染器 setUniform 名称一致性；阶段一常开，接入工具栏后可降为调试开关
    if (QOpenGLContext *ctx = QOpenGLContext::currentContext()) {
        auto *fns = ctx->functions();
        GLint count = 0;
        fns->glGetProgramiv(p->programId(), GL_ACTIVE_UNIFORMS, &count);
        std::fprintf(stderr, "[GlassShader] %s linked, %d active uniform(s):\n",
                     qPrintable(name), count);
        for (GLint i = 0; i < count; ++i) {
            char buf[128] = {0};
            GLenum type = 0;
            GLsizei len = 0;
            GLint size = 0;
            fns->glGetActiveUniform(p->programId(), GLuint(i), sizeof(buf), &len, &size,
                                    &type, buf);
            std::fprintf(stderr, "  - %s (loc=%d)\n", buf,
                         fns->glGetUniformLocation(p->programId(), buf));
        }
        std::fflush(stderr);
    }
    return p;
}
