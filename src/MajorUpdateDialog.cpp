// LumaInk (原 WGR - Writing Glass Realtime) | 开发者：WGR
// LumaInk v1.3 重大更新弹窗实现：WgrMajorUpdate.qml + WgrGlassPanel 液态玻璃材质。
#include "MajorUpdateDialog.h"

#include <QApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QQuickItem>
#include <QQuickWidget>
#include <QScreen>
#include <QShowEvent>
#include <QUrl>

#ifdef Q_OS_WIN
#  include <windows.h>
#endif

MajorUpdateDialog::MajorUpdateDialog(bool dark, QWidget *parent)
    : QWidget(parent,
              Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                  | Qt::NoDropShadowWindowHint),
      m_dark(dark) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setWindowTitle(QStringLiteral("重大更新 - LumaInk"));
    if (QApplication::windowIcon().isNull() == false)
        setWindowIcon(QApplication::windowIcon());
    setFixedSize(560, 560);

    m_view = new QQuickWidget(this);
    m_view->setResizeMode(QQuickWidget::SizeViewToRootObject);
    m_view->setClearColor(Qt::transparent);
    m_view->setFocusPolicy(Qt::NoFocus);
    m_view->setGeometry(rect());
    m_view->setSource(QUrl(QStringLiteral("qrc:/qmlui/WgrMajorUpdate.qml")));
    if (QQuickItem *root = m_view->rootObject()) {
        root->setProperty("darkMode", m_dark);
        // QML 信号 → C++ 信号（旧式 connect 支持 QML 声明信号）
        connect(root, SIGNAL(ignoreRequested()), this, SIGNAL(ignoreRequested()));
        connect(root, SIGNAL(neverRemindRequested()), this, SIGNAL(neverRemindRequested()));
    }
    if (m_view) m_view->show();

    if (QScreen *s = QGuiApplication::primaryScreen()) {
        const QRect g = s->availableGeometry();
        move(g.center().x() - width() / 2, g.center().y() - height() / 2);
    }
}

MajorUpdateDialog::~MajorUpdateDialog() = default;

void MajorUpdateDialog::setDarkTheme(bool dark) {
    m_dark = dark;
    if (m_view) {
        if (QQuickItem *root = m_view->rootObject())
            root->setProperty("darkMode", m_dark);
    }
}

void MajorUpdateDialog::keyPressEvent(QKeyEvent *e) {
    if (e && e->key() == Qt::Key_Escape) {
        e->accept();
        emit ignoreRequested();
        return;
    }
    QWidget::keyPressEvent(e);
}

void MajorUpdateDialog::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
#ifdef Q_OS_WIN
    // 批注层/工具栏均为置顶窗口，弹窗必须位于其上方，且不抢走长期焦点。
    SetWindowPos(reinterpret_cast<HWND>(winId()), HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
#endif
    raise();
    activateWindow();
}