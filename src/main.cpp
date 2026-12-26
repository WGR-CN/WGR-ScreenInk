// WGR - Writing Glass Realtime（屏幕批注软件）
// 开发者：WGR | 许可证：GPL-3.0-or-later
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QIcon>
#include <QLibraryInfo>
#include <QLockFile>
#include <QMutex>
#include <QPainter>
#include <QPixmap>
#include <QTextStream>
#include <QTimer>
#include <QTranslator>
#include <cstdio>

#include "MainWindow.h"
#ifdef WGR_QML_UI
#include "Ui3SelfTest.h"
#include "Ui4SelfTest.h"
#include "Settings2SelfTest.h"
#endif

static QIcon makeAppIcon() {
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#2F7BFF"));
    p.drawEllipse(3, 3, 58, 58);
    QPen pen(Qt::white, 7, Qt::SolidLine, Qt::RoundCap);
    p.setPen(pen);
    p.drawLine(20, 45, 45, 20);
    return QIcon(pix);
}

#ifdef WGR_QML_UI
// UI-3 候选自测日志：写入 <outDir>/candidate_run.log（含 QML/Qt 警告），
// 仅命令行 --ui3-selftest / --ui3-resume 时安装，不影响正常生产日志行为。
static QMutex g_ui3LogMutex;
static QFile *g_ui3LogFile = nullptr;
static QtMessageHandler g_prevHandler = nullptr;

static void ui3MessageHandler(QtMsgType type, const QMessageLogContext &ctx,
                              const QString &msg) {
    const char *tag = "INFO";
    switch (type) {
    case QtDebugMsg: tag = "DEBUG"; break;
    case QtInfoMsg: tag = "INFO"; break;
    case QtWarningMsg: tag = "WARN"; break;
    case QtCriticalMsg: tag = "CRITICAL"; break;
    case QtFatalMsg: tag = "FATAL"; break;
    }
    {
        QMutexLocker locker(&g_ui3LogMutex);
        if (g_ui3LogFile && g_ui3LogFile->isOpen()) {
            QTextStream ts(g_ui3LogFile);
            ts.setEncoding(QStringConverter::Utf8);
            ts << "[" << tag << "] " << msg << "\n";
            ts.flush();
        }
        std::fprintf(stderr, "[%s] %s\n", tag, qUtf8Printable(msg));
        std::fflush(stderr);
    }
    Q_UNUSED(ctx);
}

static void installUi3Logging(const QString &outDir) {
    QDir().mkpath(outDir);
    if (!g_ui3LogFile) {
        g_ui3LogFile = new QFile(QDir(outDir).filePath(QStringLiteral("candidate_run.log")));
        if (g_ui3LogFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            g_prevHandler = qInstallMessageHandler(ui3MessageHandler);
        }
    }
}
#endif

int main(int argc, char *argv[]) {
    // 自定义 UI-3 / UI-4 自测参数在 QApplication 之前扫描，避免 Qt 改写 argv 影响解析
    QString ui3Mode;
    QString ui3OutDir;
    QString ui4Mode = QStringLiteral("main");
    QString ui4OutDir;
    bool ui4Enabled = false;
    QString settings2Mode;
    QString settings2OutDir;
    for (int i = 1; i < argc; ++i) {
        const QByteArray a(argv[i]);
        if (a == "--ui3-selftest" && i + 1 < argc) {
            ui3Mode = "selftest";
            ui3OutDir = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--ui3-resume" && i + 1 < argc) {
            ui3Mode = "resume";
            ui3OutDir = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--ui4-selftest" && i + 1 < argc) {
            ui4Enabled = true;
            ui4OutDir = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--ui4-mode" && i + 1 < argc) {
            ui4Mode = QString::fromLocal8Bit(argv[++i]).toLower();
        } else if (a == "--settings2-selftest" && i + 1 < argc) {
            settings2Mode = "selftest";
            settings2OutDir = QString::fromLocal8Bit(argv[++i]);
        } else if (a == "--settings2-resume" && i + 1 < argc) {
            settings2Mode = "resume";
            settings2OutDir = QString::fromLocal8Bit(argv[++i]);
        }
    }

    QApplication app(argc, argv);
    QApplication::setFont(QFont("Microsoft YaHei UI", 9));
    QApplication::setApplicationName("WGR");
    QApplication::setApplicationDisplayName("WGR - Writing Glass Realtime");
    QApplication::setApplicationVersion("1.0.0");
    QApplication::setOrganizationName("WGR");
    QApplication::setOrganizationDomain("wgr.local");
    app.setQuitOnLastWindowClosed(false);
    app.setWindowIcon(makeAppIcon());

#ifdef WGR_QML_UI
    if (ui4Enabled)
        installUi3Logging(ui4OutDir);
    else if (!settings2Mode.isEmpty())
        installUi3Logging(settings2OutDir);
    else if (!ui3Mode.isEmpty())
        installUi3Logging(ui3OutDir);
#endif

    // 中文本地化：加载 Qt 自带简体中文翻译，覆盖 QColorDialog（「…」自定义颜色
    // 对话框）、文本框右键菜单等全部 Qt 标准件文案。随 exe 部署
    // translations\qtbase_zh_CN.qm；查找顺序：exe\translations → exe 目录 →
    // Qt 安装目录（开发机兜底）。缺失时静默回退英文，不影响功能。
    QTranslator *qtZh = new QTranslator(&app);
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!qtZh->load("qtbase_zh_CN", appDir + "/translations")
        && !qtZh->load("qtbase_zh_CN", appDir)
        && !qtZh->load("qtbase_zh_CN",
                       QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        // 三处均无 .qm（如未部署 translations 目录且非开发机）：静默回退英文
    }
    app.installTranslator(qtZh);

    // 单实例：开机自启与手动启动并存时，后启动的进程直接退出（锁文件在 exe 同目录，D 盘）
    QLockFile instanceLock(QDir(QCoreApplication::applicationDirPath()).filePath("wgr.lock"));
    if (!instanceLock.tryLock(0)) return 0;

    MainWindow w;
    if (!w.start()) return 0;  // 不同意使用须知：直接结束进程
#ifdef WGR_QML_UI
    if (ui4Enabled) {
        Ui4SelfTest tester(&w, ui4OutDir, ui4Mode);
        QTimer::singleShot(0, &tester, &Ui4SelfTest::start);
        const int rc = app.exec();
        return tester.finishAfterExec(rc) ? 0 : 1;
    }
    if (!settings2Mode.isEmpty()) {
        Settings2SelfTest tester(&w, settings2OutDir, settings2Mode == QLatin1String("resume"));
        QTimer::singleShot(0, &tester, &Settings2SelfTest::start);
        const int rc = app.exec();
        return tester.finishAfterExec(rc) ? 0 : 1;
    }
    if (!ui3Mode.isEmpty()) {
        Ui3SelfTest tester(&w, ui3OutDir, ui3Mode == QLatin1String("resume"));
        QTimer::singleShot(0, &tester, &Ui3SelfTest::start);
        const int rc = app.exec();
        return tester.finishAfterExec(rc) ? 0 : 1;
    }
#endif
    return app.exec();
}