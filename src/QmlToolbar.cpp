// WGR - Writing Glass Realtime | GPL-3.0-or-later
#include "QmlToolbar.h"
#include "WgrBridge.h"

#include <QEvent>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQmlContext>
#include <QQuickWidget>
#include <QResizeEvent>
#include <QScreen>
#include <QUrl>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// Tool 枚举 <-> QML 语义编号映射
// 生产：0 Cursor 1 Pen 2 Highlighter 3 Eraser
// QML：0 画笔 1 荧光笔 2 箭头(鼠标) 3 橡皮
static int toolToQml(Tool t) {
    switch (t) {
    case Tool::Cursor: return 2;
    case Tool::Highlighter: return 1;
    case Tool::Eraser: return 3;
    case Tool::Pen: break;
    }
    return 0;
}

static Tool qmlToTool(int t) {
    switch (t) {
    case 2: return Tool::Cursor;
    case 1: return Tool::Highlighter;
    case 3: return Tool::Eraser;
    case 0: break;
    }
    return Tool::Pen;
}

QmlToolbar::QmlToolbar(QWidget *parent)
    : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                        | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setWindowTitle("WGR 工具栏");

    m_bridge = new WgrBridge(this);

    m_view = new QQuickWidget(this);
    m_view->setResizeMode(QQuickWidget::SizeViewToRootObject);
    m_view->setClearColor(Qt::transparent);
    // 上下文属性必须在 source 加载前注入（Qt 要求），单次加载
    m_view->rootContext()->setContextProperty("bridge", m_bridge);
    m_view->setSource(QUrl("qrc:/qmlui/qml_toolbar.qml"));
    m_view->installEventFilter(this);

    // QML -> 宿主信号映射（全部经桥转发，QML 不接触核心对象）
    connect(m_bridge, &WgrBridge::qmlToolChanged, this, [this](int t) {
        emit toolSelected(static_cast<int>(qmlToTool(t)));
    });
    connect(m_bridge, &WgrBridge::colorPicked, this, &QmlToolbar::colorSelected);
    connect(m_bridge, &WgrBridge::undoRequested, this, &QmlToolbar::undoRequested);
    connect(m_bridge, &WgrBridge::redoRequested, this, &QmlToolbar::redoRequested);
    connect(m_bridge, &WgrBridge::clearRequested, this, &QmlToolbar::clearRequested);
    connect(m_bridge, &WgrBridge::quitRequested, this, &QmlToolbar::quitRequested);
    connect(m_bridge, &WgrBridge::exitShowRequested, this, &QmlToolbar::exitSlideshowRequested);
    connect(m_bridge, &WgrBridge::pageFlipRequested, this, &QmlToolbar::pageFlipRequested);
    connect(m_bridge, &WgrBridge::autostartToggleRequested, this, &QmlToolbar::autostartToggleRequested);

    // 几何同步：弹层开合 / 收起展开都会改变 QML 根尺寸
    connect(m_bridge, &WgrBridge::popupChanged, this, &QmlToolbar::syncWindowGeometry);
    connect(m_bridge, &WgrBridge::collapsedChanged, this, &QmlToolbar::syncWindowGeometry);
}

QmlToolbar::~QmlToolbar() = default;

void QmlToolbar::setActive(Tool t) {
    m_bridge->setQmlTool(toolToQml(t));
}

void QmlToolbar::setColor(const QColor &c) {
    m_bridge->setCurrentColor(c);
}

void QmlToolbar::setWidth(qreal w) {
    m_bridge->setBrushWidth(w);
}

void QmlToolbar::setUndoRedo(bool undo, bool redo) {
    m_bridge->setCanUndo(undo);
    m_bridge->setCanRedo(redo);
}

void QmlToolbar::setPageInfo(int current, int total) {
    m_bridge->setPageCurrent(current);
    m_bridge->setPageTotal(total);
}

void QmlToolbar::placeBottomCenter() {
    QScreen *s = QGuiApplication::primaryScreen();
    if (!s) return;
    const QRect a = s->availableGeometry();
    // 与旧 Toolbar 对齐：pill 视觉底缘距任务栏上沿约 10px
    m_anchorBottom = a.bottom() + 1 - 10;
    syncWindowGeometry();
}

void QmlToolbar::placeBottomEdge() {
    QScreen *s = QGuiApplication::primaryScreen();
    if (!s) return;
    const QRect g = s->geometry();
    m_anchorBottom = g.bottom() + 1;
    syncWindowGeometry();
}

void QmlToolbar::showAnimated() {
    syncWindowGeometry();
    show();
}

void QmlToolbar::setSlideshowMode(bool on) {
    if (m_slideshow == on) return;
    m_slideshow = on;
    m_bridge->setSlideshow(on);
    if (on) placeBottomEdge();
    else placeBottomCenter();
    syncWindowGeometry();
}

void QmlToolbar::collapse() {
    m_collapsed = true;
    m_bridge->setCollapsed(true);
    syncWindowGeometry();
}

void QmlToolbar::expand() {
    m_collapsed = false;
    m_bridge->setCollapsed(false);
    syncWindowGeometry();
}

void QmlToolbar::showCollapsed() {
    m_collapsed = true;
    m_bridge->setCollapsed(true);
    syncWindowGeometry();
    show();
}

void QmlToolbar::setAutostart(bool on) {
    m_bridge->setAutostart(on);
}

void QmlToolbar::enforceTopmost() {
#ifdef Q_OS_WIN
    if (!isVisible()) return;
    SetWindowPos(reinterpret_cast<HWND>(winId()), HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
}

int QmlToolbar::pillBottomOffset() const {
    // 收起细条：条高 8 位于窗口底部（窗口高 16）
    return m_collapsed ? 16 : 62;   // 正常：顶部余量 6 + pill 56
}

void QmlToolbar::syncWindowGeometry() {
    if (!m_view) return;
    QScreen *s = QGuiApplication::primaryScreen();
    if (!s) return;
    const QRect root = m_view->rootObject()
                           ? QRect(0, 0, m_view->rootObject()->width(), m_view->rootObject()->height())
                           : QRect();
    const int w = root.width() > 0 ? root.width() : 640;
    const int h = root.height() > 0 ? root.height() : 76;
    // pill 视觉底缘锚点固定：窗口底 = 锚点 + (窗口高 - pill 底偏移)
    const int y = static_cast<int>(m_anchorBottom) - (pillBottomOffset() - h);
    const int x = s->geometry().center().x() - w / 2;
    setGeometry(x, y, w, h);
}

bool QmlToolbar::eventFilter(QObject *watched, QEvent *e) {
    if (watched == m_view && e->type() == QEvent::Resize) {
        // SizeViewToRootObject：view 自动随 QML 根尺寸变化（弹层开合/收起展开），
        // 外层窗口同步为 view 尺寸，位置按 pill 视觉底缘锚点计算
        syncWindowGeometry();
    }
    return QWidget::eventFilter(watched, e);
}

void QmlToolbar::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    if (m_view) m_view->setGeometry(rect());
}
