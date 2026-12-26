// WGR - Writing Glass Realtime | GPL-3.0-or-later
#include "QmlToolbar.h"
#include "WgrBridge.h"

#include <QAbstractAnimation>
#include <QEnterEvent>
#include <QEvent>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QQuickItem>
#include <QQmlContext>
#include <QQuickWidget>
#include <QResizeEvent>
#include <QScreen>
#include <QUrl>
#include <functional>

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

// ---- 收起态贴边箭头：屏幕左右边缘垂直居中，点击后工具栏底部中央淡入 ----
class QmlToolbar::EdgeHandle : public QWidget {
public:
    enum Side { Left, Right };
    EdgeHandle(Side side, bool lightMode)
        : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                            | Qt::NoDropShadowWindowHint),
          m_side(side), m_lightMode(lightMode) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_NoSystemBackground);
        setFixedSize(20, 72);
        setCursor(Qt::PointingHandCursor);
    }

    void setLightMode(bool light) { m_lightMode = light; update(); }

    std::function<void()> onClicked;    // 点击回调（避免 .cpp 内类走 moc）

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect();
        const qreal rad = 9.0;
        // UI-2 Liquid Glass edge handle: vertical glass gradient + rim light + chevron.
        const QRectF body = r.adjusted(1.0, 1.0, -1.0, -1.0);
        QPainterPath path;
        path.addRoundedRect(body, rad, rad);

        QLinearGradient bg(0, 0, 0, height());
        if (m_lightMode) {
            bg.setColorAt(0.0, QColor(255, 255, 255, 246));
            bg.setColorAt(0.55, QColor(248, 251, 252, 234));
            bg.setColorAt(1.0, QColor(232, 239, 243, 228));
        } else {
            bg.setColorAt(0.0, QColor(58, 66, 76, 242));
            bg.setColorAt(0.55, QColor(37, 43, 50, 234));
            bg.setColorAt(1.0, QColor(22, 26, 31, 230));
        }
        p.fillPath(path, bg);

        // soft top sheen clipped to the capsule
        p.save();
        p.setClipPath(path);
        QLinearGradient sheen(0, 0, 0, 34);
        sheen.setColorAt(0.0, m_lightMode ? QColor(255, 255, 255, 190)
                                          : QColor(255, 255, 255, 40));
        sheen.setColorAt(0.35, QColor(255, 255, 255, 0));
        p.fillRect(QRectF(0, 0, width(), 34), sheen);
        if (m_hover)
            p.fillRect(QRectF(0, 0, width(), height()),
                       m_lightMode ? QColor(14, 156, 148, 22)
                                   : QColor(45, 212, 200, 26));
        p.restore();

        // outer hairline + inner specular rim
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(m_lightMode ? QColor(15, 23, 42, 38) : QColor(255, 255, 255, 42), 1.0));
        p.drawPath(path);
        QPainterPath inner;
        inner.addRoundedRect(body.adjusted(1.0, 1.0, -1.0, -1.0), rad - 1.0, rad - 1.0);
        p.setPen(QPen(m_lightMode ? QColor(255, 255, 255, 160) : QColor(255, 255, 255, 38), 1.0));
        p.drawPath(inner);

        // inward chevron (left handle points right, right handle points left)
        const qreal cx = width() / 2.0, cy = height() / 2.0;
        const QColor accent = m_lightMode ? QColor(14, 156, 148) : QColor(45, 212, 200);
        const QColor fg = m_hover ? accent
                                  : (m_lightMode ? QColor(26, 29, 33, 238)
                                                 : QColor(240, 243, 247, 238));
        QPen pen(fg, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        QPainterPath chevron;
        if (m_side == Left) {
            chevron.moveTo(cx - 2.4, cy - 6.4);
            chevron.lineTo(cx + 2.8, cy);
            chevron.lineTo(cx - 2.4, cy + 6.4);
        } else {
            chevron.moveTo(cx + 2.4, cy - 6.4);
            chevron.lineTo(cx - 2.8, cy);
            chevron.lineTo(cx + 2.4, cy + 6.4);
        }
        p.drawPath(chevron);

        if (m_hover) {   // small accent tick at the center of the handle
            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            p.drawEllipse(QPointF(cx + (m_side == Left ? 5.0 : -5.0), cy), 1.6, 1.6);
        }
    }

    void mousePressEvent(QMouseEvent *) override { if (onClicked) onClicked(); }
    void enterEvent(QEnterEvent *e) override { m_hover = true; update(); QWidget::enterEvent(e); }
    void leaveEvent(QEvent *e) override { m_hover = false; update(); QWidget::leaveEvent(e); }

private:
    Side m_side;
    bool m_lightMode;
    bool m_hover = false;
};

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
    connect(m_bridge, &WgrBridge::colorPicked, this, [this](const QColor &c) {
        m_bridge->setCurrentColor(c);   // 同步选中环/笔刷预览
        emit colorSelected(c);
    });
    connect(m_bridge, &WgrBridge::brushWidthChanged, this, &QmlToolbar::widthSelected);
    connect(m_bridge, &WgrBridge::undoRequested, this, &QmlToolbar::undoRequested);
    connect(m_bridge, &WgrBridge::redoRequested, this, &QmlToolbar::redoRequested);
    connect(m_bridge, &WgrBridge::clearRequested, this, &QmlToolbar::clearRequested);
    connect(m_bridge, &WgrBridge::quitRequested, this, &QmlToolbar::quitRequested);
    connect(m_bridge, &WgrBridge::exitShowRequested, this, &QmlToolbar::exitSlideshowRequested);
    connect(m_bridge, &WgrBridge::pageFlipRequested, this, &QmlToolbar::pageFlipRequested);
    connect(m_bridge, &WgrBridge::autostartToggleRequested, this, &QmlToolbar::autostartToggleRequested);
    connect(m_bridge, &WgrBridge::darkModeChanged, this, &QmlToolbar::themeChanged);
    // 收起/展开信号：QML pill 的收起按钮与展开请求都经桥转发
    connect(m_bridge, &WgrBridge::collapseRequested, this, &QmlToolbar::collapse);
    connect(m_bridge, &WgrBridge::expandRequested, this, &QmlToolbar::expand);

    // 系统主题一次读取（收起箭头配色跟随系统深浅）
#ifdef Q_OS_WIN
    {
        HKEY hk;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hk) == ERROR_SUCCESS) {
            DWORD v = 1, sz = sizeof(v);
            if (RegQueryValueExW(hk, L"AppsUseLightTheme", nullptr, nullptr,
                reinterpret_cast<LPBYTE>(&v), &sz) == ERROR_SUCCESS)
                m_lightMode = v != 0;
            RegCloseKey(hk);
        }
    }
#endif

    // 两侧收起箭头（独立顶级小窗口，收起态显示，点击展开工具栏）
    m_leftHandle = new EdgeHandle(EdgeHandle::Left, m_lightMode);
    m_rightHandle = new EdgeHandle(EdgeHandle::Right, m_lightMode);
    m_leftHandle->hide();
    m_rightHandle->hide();
    m_leftHandle->onClicked = [this] { expand(); };
    m_rightHandle->onClicked = [this] { expand(); };

    // 几何同步：弹层开合 / 收起展开都会改变 QML 根尺寸
    connect(m_bridge, &WgrBridge::popupChanged, this, &QmlToolbar::syncWindowGeometry);
    connect(m_bridge, &WgrBridge::collapsedChanged, this, &QmlToolbar::syncWindowGeometry);
    connect(m_bridge, &WgrBridge::slideshowChanged, this, &QmlToolbar::syncWindowGeometry);
}

QmlToolbar::~QmlToolbar() {
    stopAnim();
    // QML 绑定引用 bridge：先销毁 QML 场景再让 QObject 子对象析构，避免退出期空引用告警
    delete m_view;          // QQuickWidget 及其 QML 引擎先于 WgrBridge 析构
    m_view = nullptr;
    delete m_leftHandle;
    delete m_rightHandle;
}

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
    if (m_collapsed) updateHandlesGeometry();
}

void QmlToolbar::placeBottomEdge() {
    QScreen *s = QGuiApplication::primaryScreen();
    if (!s) return;
    const QRect g = s->geometry();
    m_anchorBottom = g.bottom() + 1;
    syncWindowGeometry();
    if (m_collapsed) updateHandlesGeometry();
}

void QmlToolbar::stopAnim() {
    if (m_anim) {
        m_anim->stop();
        delete m_anim;
        m_anim = nullptr;
    }
}

void QmlToolbar::showHandlesAnimated() {
    updateHandlesGeometry();
    auto fadeIn = [](QWidget *w) {
        if (!w) return;
        w->setWindowOpacity(0.0);
        w->show();
        auto *a = new QPropertyAnimation(w, "windowOpacity", w);
        a->setDuration(180);
        a->setStartValue(0.0);
        a->setEndValue(1.0);
        a->setEasingCurve(QEasingCurve::OutCubic);
        a->start(QAbstractAnimation::DeleteWhenStopped);
    };
    fadeIn(m_leftHandle);
    fadeIn(m_rightHandle);
}

void QmlToolbar::finishCollapse() {
    hide();
    setWindowOpacity(1.0);
    m_bridge->setCollapsed(true);       // 强制关闭弹层
    showHandlesAnimated();              // 两侧贴边箭头淡入接管
}

void QmlToolbar::showAnimated() {
    stopAnim();
    syncWindowGeometry();
    const QRect target = geometry();
    setWindowOpacity(0.0);
    move(target.x(), target.y() + 8);
    show();
    // 底部中央上滑 + 淡入（240ms，与 UI-2 设计动效体系一致）
    auto *group = new QParallelAnimationGroup(this);
    auto *fade = new QPropertyAnimation(this, "windowOpacity", group);
    fade->setDuration(220);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->setEasingCurve(QEasingCurve::OutCubic);
    auto *slide = new QPropertyAnimation(this, "pos", group);
    slide->setDuration(240);
    slide->setStartValue(QPoint(target.x(), target.y() + 8));
    slide->setEndValue(target.topLeft());
    slide->setEasingCurve(QEasingCurve::OutCubic);
    m_animTargetRect = target;
    m_anim = group;
    connect(group, &QAbstractAnimation::finished, this, [this, group] {
        if (m_anim == group) m_anim = nullptr;
        setWindowOpacity(1.0);
    });
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void QmlToolbar::setSlideshowMode(bool on) {
    if (m_slideshow == on) return;
    m_slideshow = on;
    m_bridge->setSlideshow(on);
    if (on) {
        // 与 classic Toolbar 对齐：收起状态下进入放映自动展开并贴屏幕底缘，
        // 保证翻页条、批注栏与“退出放映”同时可用。
        placeBottomEdge();
        if (m_collapsed || !isVisible()) expand();
        else syncWindowGeometry();
    } else {
        // 与 classic Toolbar 对齐：放映结束后回到任务栏上方并自动贴边收起。
        placeBottomCenter();
        if (isVisible() && !m_collapsed) collapse();
        else syncWindowGeometry();
    }
}

void QmlToolbar::collapse() {
    if (m_collapsed) return;
    m_collapsed = true;
    stopAnim();
    if (!isVisible()) {
        finishCollapse();
        return;
    }
    const QRect start = geometry();
    m_animTargetRect = start;
    const qreal startOpacity = windowOpacity() > 0.01 ? windowOpacity() : 1.0;
    auto *group = new QParallelAnimationGroup(this);
    auto *fade = new QPropertyAnimation(this, "windowOpacity", group);
    fade->setDuration(140);
    fade->setStartValue(startOpacity);
    fade->setEndValue(0.0);
    fade->setEasingCurve(QEasingCurve::InCubic);
    auto *slide = new QPropertyAnimation(this, "pos", group);
    slide->setDuration(140);
    slide->setStartValue(start.topLeft());
    slide->setEndValue(QPoint(start.x(), start.y() + 8));
    slide->setEasingCurve(QEasingCurve::InCubic);
    m_anim = group;
    connect(group, &QAbstractAnimation::finished, this, [this, group] {
        if (m_anim == group) m_anim = nullptr;
        finishCollapse();
    });
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void QmlToolbar::expand() {
    stopAnim();
    m_collapsed = false;
    m_bridge->setCollapsed(false);
    m_leftHandle->hide();
    m_rightHandle->hide();
    setWindowOpacity(1.0);
    showAnimated();                     // 底部中央上滑淡入
}

void QmlToolbar::showCollapsed() {
    stopAnim();
    m_collapsed = true;
    m_bridge->setCollapsed(true);
    hide();
    showHandlesAnimated();
}

void QmlToolbar::setAutostart(bool on) {
    m_bridge->setAutostart(on);
}

void QmlToolbar::setDarkTheme(bool dark) {
    m_bridge->setDarkMode(dark);
}

void QmlToolbar::openSettings() {
    if (m_collapsed || !isVisible()) expand();
    m_bridge->openPopup(QStringLiteral("settings"));
}

void QmlToolbar::enforceTopmost() {
#ifdef Q_OS_WIN
    const auto pin = [](QWidget *w) {
        if (!w || !w->isVisible()) return;
        SetWindowPos(reinterpret_cast<HWND>(w->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    };
    pin(this);
    pin(m_leftHandle);
    pin(m_rightHandle);
#endif
}

void QmlToolbar::updateHandlesGeometry() {
    QScreen *s = QGuiApplication::primaryScreen();
    if (!s) return;
    const QRect g = s->geometry();
    const int cy = g.center().y() - 36;    // 垂直居中（高 72）
    m_leftHandle->setGeometry(g.left(), cy, 20, 72);
    m_rightHandle->setGeometry(g.right() - 19, cy, 20, 72);
}

int QmlToolbar::pillBottomOffset() const {
    // 收起细条：窗口高 16，条底贴窗口底；正常/弹层：qml_toolbar.qml 中 pill 底距根底部 10px
    const int rootH = (m_view && m_view->rootObject())
                          ? qRound(m_view->rootObject()->height()) : 76;
    return m_collapsed ? rootH : qMax(0, rootH - 10);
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
    // pill 视觉底缘锚点固定：窗口顶 = 锚点 - pill 底在窗口内的偏移（弹层向上扩展，pill 不动）
    const int y = static_cast<int>(m_anchorBottom) - pillBottomOffset();
    const int x = s->geometry().center().x() - w / 2;
    const QRect target(x, y, w, h);
    if (m_anim) {
        // 动效进行中：若目标几何未变，保留上滑/淡入过程，不要打断 pos 动画；
        // 若弹层/放映切换改变了目标几何，则立即落位（例如从收起态直接打开设置中心）。
        if (target == m_animTargetRect)
            return;
        stopAnim();
        setWindowOpacity(1.0);
    }
    setGeometry(target);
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
