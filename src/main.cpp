// WGR - Writing Glass Realtime（屏幕批注软件）
// 开发者：WGR | 许可证：GPL-3.0-or-later
#include <QApplication>
#include <QDir>
#include <QFont>
#include <QIcon>
#include <QLockFile>
#include <QPainter>
#include <QPixmap>
#include <QSurfaceFormat>

#include "MainWindow.h"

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

int main(int argc, char *argv[]) {
    // 与 Phase 2 已验证测试一致：GL 3.3 Core 全局默认格式（必须在 QApplication 之前设置）。
    // 生产此前缺失该设置，且玻璃窗口在 showEvent 栈内嵌套启动 + opacity 0，
    // 导致 initializeGL 永不执行 → 2.5s 超时降级 QSS（详见 Toolbar::showEvent 注释）。
    QSurfaceFormat glFmt;
    glFmt.setVersion(3, 3);
    glFmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(glFmt);

    QApplication app(argc, argv);
    QApplication::setFont(QFont("Microsoft YaHei UI", 9));
    QApplication::setApplicationName("WGR");
    QApplication::setApplicationDisplayName("WGR - Writing Glass Realtime");
    QApplication::setApplicationVersion("1.0.0");
    QApplication::setOrganizationName("WGR");
    QApplication::setOrganizationDomain("wgr.local");
    app.setQuitOnLastWindowClosed(false);
    app.setWindowIcon(makeAppIcon());

    // 单实例：开机自启与手动启动并存时，后启动的进程直接退出（锁文件在 exe 同目录，D 盘）
    QLockFile instanceLock(QDir(QCoreApplication::applicationDirPath()).filePath("wgr.lock"));
    if (!instanceLock.tryLock(0)) return 0;

    MainWindow w;
    if (!w.start()) return 0;  // 不同意使用须知：直接结束进程
    return app.exec();
}
