// Integration option B: QQuickWidget embedded in a QWidget host.
// Demonstrates mixing Qt Widgets chrome (real buttons) with Quick content,
// and C++ -> QML property push through the shared bridge.
// Also hosts the offscreen --shot capture path: QQuickWidget::grabFramebuffer
// reads back the GPU frame (ShaderEffect/MultiEffect blur included), unlike
// QQuickWindow::grabWindow which silently falls back to software rendering.
#include <QApplication>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQuickWidget>
#include <QWidget>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QDir>
#include <QFile>
#include <QDebug>
#include <QCommandLineParser>
#include <QTimer>
#include <QThread>

#include "WgrBridge.h"

static QString findQmlRoot()
{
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
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("WGR-UIPrototype-QuickWidget"));

    WgrBridge bridge;

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption shotOpt(QStringLiteral("shot"),
                               QStringLiteral("render offscreen, save to <file>, exit"),
                               QStringLiteral("shot"));
    QCommandLineOption darkOpt(QStringLiteral("dark"), QStringLiteral("start in dark theme"));
    QCommandLineOption qmlOpt(QStringLiteral("qml"),
                              QStringLiteral("load <file>.qml from the qml root"),
                              QStringLiteral("qml"), QStringLiteral("main.qml"));
    parser.addOption(shotOpt);
    parser.addOption(darkOpt);
    parser.addOption(qmlOpt);
    parser.process(app);
    const bool shotMode = parser.isSet(shotOpt);
    const QString shotPath = shotMode ? parser.value(shotOpt) : QString();
    const QString qmlName = parser.value(qmlOpt);
    if (parser.isSet(darkOpt))
        bridge.setDarkMode(true);

    const QString qmlRoot = findQmlRoot();
    if (qmlRoot.isEmpty()) {
        qCritical() << "qml root not found";
        return 2;
    }

    if (shotMode) {
        // Fully offscreen: a hidden QWidget host + QQuickWidget. Never shown,
        // never touches the desktop; the frame comes back from the GPU.
        QWidget host;
        host.setAttribute(Qt::WA_DontShowOnScreen, true);   // full realize, zero on-screen presence
        host.resize(980, 640);
        auto *quick = new QQuickWidget(&host);
        quick->setGeometry(0, 0, 980, 640);
        QQmlEngine *engine = quick->engine();
        engine->addImportPath(qmlRoot);
        engine->addImportPath(
            QStringLiteral("D:/WGR-ScreenInk/toolchain/ui-prototype/vendor/rinui-wheel"));
        engine->rootContext()->setContextProperty(QStringLiteral("bridge"), &bridge);
        quick->setResizeMode(QQuickWidget::ResizeMode::SizeRootObjectToView);
        quick->setClearColor(Qt::transparent);
        quick->setSource(QUrl::fromLocalFile(qmlRoot + QStringLiteral("/") + qmlName));
        if (quick->status() != QQuickWidget::Status::Ready) {
            qCritical() << "QML load failed:" << quick->errors();
            return 3;
        }
        host.show();   // realizes the widget tree; invisible due to WA_DontShowOnScreen

        const QString logPath = QDir(qmlRoot).filePath(QStringLiteral("../shots/shotlog.txt"));
        QFile logFile(logPath);
        logFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);

        // Give the engine a few event-loop passes (live sources, Canvas noise),
        // then read the GPU frame back.
        QTimer::singleShot(250, &app, [&app, quick, shotPath, logPath]() {
            for (int i = 0; i < 3; ++i) {
                QCoreApplication::processEvents();
                QThread::msleep(30);
            }
            const QImage img = quick->grabFramebuffer();
            QFile lf(logPath);
            lf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text);
            if (img.isNull()) {
                qCritical() << "grabFramebuffer returned null";
                lf.write("grabFramebuffer returned null image\n");
                lf.close();
                QCoreApplication::exit(4);
                return;
            }
            if (!img.save(shotPath)) {
                lf.write(QString("save failed: %1\n").arg(shotPath).toUtf8());
                lf.close();
                QCoreApplication::exit(4);
                return;
            }
            lf.write(QString("shot saved: %1 %2x%3\n").arg(shotPath).arg(img.width()).arg(img.height()).toUtf8());
            lf.close();
            QCoreApplication::exit(0);
        });

        return app.exec();
    }

    QWidget host;
    host.setWindowTitle(QStringLiteral("WGR UI Prototype - QQuickWidget mode"));
    host.resize(980, 700);

    auto *quick = new QQuickWidget(&host);
    // Qt 6: QQuickWidget owns its engine; inject paths and context there.
    QQmlEngine *engine = quick->engine();
    engine->addImportPath(qmlRoot);
    engine->addImportPath(
        QStringLiteral("D:/WGR-ScreenInk/toolchain/ui-prototype/vendor/rinui-wheel"));
    engine->rootContext()->setContextProperty(QStringLiteral("bridge"), &bridge);
    quick->setResizeMode(QQuickWidget::ResizeMode::SizeRootObjectToView);
    quick->setClearColor(Qt::transparent);
    quick->setSource(QUrl::fromLocalFile(qmlRoot + QStringLiteral("/main.qml")));
    if (quick->status() != QQuickWidget::Status::Ready) {
        qCritical() << "QML load failed:" << quick->errors();
        return 3;
    }

    // Widgets chrome row: prove the two worlds coexist and share state.
    auto *chrome = new QWidget(&host);
    auto *row = new QHBoxLayout(chrome);
    row->setContentsMargins(12, 8, 12, 8);
    auto *label = new QLabel(QStringLiteral("Qt Widgets host chrome:"), chrome);
    auto *themeBtn = new QPushButton(QStringLiteral("Toggle theme (C++ -> QML)"), chrome);
    auto *pageBtn = new QPushButton(QStringLiteral("Force page flip"), chrome);
    row->addWidget(label);
    row->addWidget(themeBtn);
    row->addWidget(pageBtn);
    row->addStretch(1);

    QObject::connect(themeBtn, &QPushButton::clicked, [&bridge]() {
        bridge.setDarkMode(!bridge.darkMode());
    });
    QObject::connect(pageBtn, &QPushButton::clicked, [&bridge]() {
        // Honest stub: triggers the core-side undo path (console log) so the
        // widget chrome visibly drives QML-side canUndo state.
        bridge.undo();
    });

    auto *rootLayout = new QVBoxLayout(&host);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addWidget(quick, 1);
    rootLayout->addWidget(chrome, 0);

    host.show();
    return app.exec();
}
