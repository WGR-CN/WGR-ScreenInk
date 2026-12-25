// Integration option A: standalone transparent frameless QQuickWindow
// (close to how a detached glass toolbar would run).
// Optional Win11 DWM system backdrop experiment, compiled but best-effort.
//
// Usage:
//   proto_quickwindow.exe            -> normal windowed run
//   proto_quickwindow.exe --shot out.png   -> offscreen render & save, exit 0
#include <QGuiApplication>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQuickView>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQmlComponent>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QDebug>
#include <QTimer>
#include <QThread>
#include <QFontDatabase>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
// MinGW 13 dwmapi.h predates the Win11 backdrop constants.
#ifndef DWMWA_SYSTEMBACKDROP_TYPE
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif
#ifndef DWMSBT_TRANSIENTWINDOW
#define DWMSBT_TRANSIENTWINDOW 3
#endif
#ifndef DWM_SYSTEMBACKDROP_TYPE
#define DWM_SYSTEMBACKDROP_TYPE int
#endif
#endif

#include "WgrBridge.h"

static QString findQmlRoot()
{
    // Resolve the qml/ directory relative to the exe (prototype layout).
    const QString here = QCoreApplication::applicationDirPath();
    for (const QString &cand : { here + QStringLiteral("/../../qml"),
                                 here + QStringLiteral("/qml"),
                                 QStringLiteral("D:/WGR-ScreenInk/toolchain/ui-prototype/qml") }) {
        if (QFile::exists(cand + QStringLiteral("/main.qml")))
            return cand;
    }
    return QString();
}

int main(int argc, char *argv[])
{
    qputenv("QSG_INFO", "1");

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("WGR-UIPrototype-QuickWindow"));

    // Bridge must exist before option parsing: --dark/--light write into it.
    WgrBridge bridge;

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption shotOpt(QStringLiteral("shot"),
                               QStringLiteral("render offscreen, save to <file>, exit"),
                               QStringLiteral("shot"));
    QCommandLineOption lightOpt(QStringLiteral("light"),
                                QStringLiteral("start in light theme"));
    QCommandLineOption darkOpt(QStringLiteral("dark"),
                               QStringLiteral("start in dark theme"));
    QCommandLineOption qmlOpt(QStringLiteral("qml"),
                              QStringLiteral("load <file>.qml from the qml root"),
                              QStringLiteral("qml"), QStringLiteral("main.qml"));
    parser.addOption(shotOpt);
    parser.addOption(lightOpt);
    parser.addOption(darkOpt);
    parser.addOption(qmlOpt);
    parser.process(app);
    const bool shotMode = parser.isSet(shotOpt);
    const QString shotPath = shotMode ? parser.value(shotOpt) : QString();
    const QString qmlName = parser.value(qmlOpt);
    if (parser.isSet(darkOpt))
        bridge.setDarkMode(true);
    else if (parser.isSet(lightOpt))
        bridge.setDarkMode(false);

    // Early breadcrumb: proves the process actually entered shot mode.
    {
        const QString bp = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("bootlog.txt"));
        QFile bb(bp);
        bb.open(QIODevice::Append | QIODevice::Text);
        bb.write(QString("entry: shotMode=%1 shotPath=%2 dark=%3 light=%4 qml=%5 args=%6\n")
                     .arg(shotMode ? QStringLiteral("1") : QStringLiteral("0"))
                     .arg(shotPath)
                     .arg(parser.isSet(darkOpt) ? QStringLiteral("1") : QStringLiteral("0"))
                     .arg(parser.isSet(lightOpt) ? QStringLiteral("1") : QStringLiteral("0"))
                     .arg(parser.value(qmlOpt))
                     .arg(QCoreApplication::arguments().join(QLatin1Char('|')))
                     .toUtf8());
        bb.close();
    }

    QQmlEngine engine;

    const QString qmlRoot = findQmlRoot();
    if (qmlRoot.isEmpty()) {
        qCritical() << "qml root not found";
        return 2;
    }
    engine.addImportPath(qmlRoot);
    // RinUI vendored wheel (import RinUI) for the comparison page.
    engine.addImportPath(QStringLiteral("D:/WGR-ScreenInk/toolchain/ui-prototype/vendor/rinui-wheel"));
    engine.rootContext()->setContextProperty(QStringLiteral("bridge"), &bridge);

    QQuickView view;
    view.setResizeMode(QQuickView::ResizeMode::SizeViewToRootObject);

    if (shotMode) {
        // NOTE: QQuickWindow::grabWindow() renders via the software rasterizer
        // on the RHI backend, so ShaderEffect/MultiEffect blur is lost here.
        // The blur-accurate offscreen capture lives in proto_quickwidget.exe
        // (--shot), which reads back the GPU frame via
        // QQuickWidget::grabFramebuffer(). This path stays as a quick fallback.
        view.setColor(Qt::transparent);
        view.setSource(QUrl::fromLocalFile(qmlRoot + QStringLiteral("/") + qmlName));
        if (view.status() != QQuickView::Status::Ready) {
            qCritical() << "QML load failed:" << view.errors();
            return 3;
        }
        view.resize(980, 640);
        view.create();
        for (int i = 0; i < 8; ++i) {
            QCoreApplication::processEvents();
            QThread::msleep(40);
        }
        const QImage img = view.grabWindow();
        const QString logPath = QDir(qmlRoot).filePath(QStringLiteral("../shots/shotlog.txt"));
        QFile logFile(logPath);
        logFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
        if (img.isNull()) {
            logFile.write("grabWindow returned null image\n");
            logFile.close();
            return 4;
        }
        if (!img.save(shotPath)) {
            logFile.write(QString("save failed: %1\n").arg(shotPath).toUtf8());
            logFile.close();
            return 4;
        }
        logFile.write(QString("shot saved: %1 %2x%3\n").arg(shotPath).arg(img.width()).arg(img.height()).toUtf8());
        logFile.close();
        return 0;
    }

    view.setColor(Qt::transparent);
    view.setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    view.setSource(QUrl::fromLocalFile(qmlRoot + QStringLiteral("/") + qmlName));
    if (view.status() != QQuickView::Status::Ready) {
        qCritical() << "QML load failed:" << view.errors();
        return 3;
    }
    view.resize(980, 640);

#ifdef Q_OS_WIN
    // Win11 system backdrop experiment (Mica/Acrylic). Best-effort: the QML
    // MultiEffect glass still works without it; this only tints the window
    // surface itself. Requires DWM; gracefully ignored on older systems.
    view.create();
    {
        HWND hwnd = reinterpret_cast<HWND>(view.winId());
        DWM_SYSTEMBACKDROP_TYPE backdropType = DWMSBT_TRANSIENTWINDOW; // Acrylic
        HRESULT hr = DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE,
                                           &backdropType, sizeof(backdropType));
        qInfo() << "DWM system backdrop hr=" << quint32(hr) << "(0 = applied)";
    }
#endif

    view.show();
    return app.exec();
}
