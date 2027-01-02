// WGR - Writing Glass Realtime | GPL-3.0-or-later
#include "QmlToolbar.h"
#include "WgrBridge.h"

#include <QAbstractAnimation>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QEnterEvent>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QMoveEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QQuickItem>
#include <QQmlContext>
#include <QQuickWidget>
#include <QResizeEvent>
#include <QScreen>
#include <QTextStream>
#include <QTimer>
#include <QTouchEvent>
#include <QUrl>
#include <QVariantMap>
#include <functional>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifdef Q_OS_WIN
// 问题 2：WH_MOUSE_LL 钩子回调无上下文参数，用文件级单例指针指向当前工具栏实例
// （应用内同一时刻仅一个 QmlToolbar；析构 / 卸载钩子时清空）。
static QmlToolbar *g_outsideClickOwner = nullptr;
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
        setToolTip(QStringLiteral("展开工具栏"));
        setAccessibleName(QStringLiteral("展开工具栏"));
    }

    void setLightMode(bool light) {
        if (m_lightMode == light) return;
        m_lightMode = light;
        update();
    }

    std::function<void()> onClicked;    // 点击回调（避免 .cpp 内类走 moc）

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect();
        const qreal rad = 9.0;
        const bool active = m_hover || m_pressed;
        // UI-2/UI-5 Liquid Glass edge handle: vertical glass gradient + rim light +
        // 1.6px inward chevron, hover/pressed accent feedback and theme sync.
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
        if (active) {
            const int alpha = m_pressed ? 46 : 24;
            p.fillRect(QRectF(0, 0, width(), height()),
                       m_lightMode ? QColor(14, 156, 148, alpha)
                                   : QColor(45, 212, 200, alpha + 4));
        }
        p.restore();

        // outer hairline + inner specular rim (accent on hover / press)
        const QColor accent = m_lightMode ? QColor(14, 156, 148) : QColor(45, 212, 200);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(active ? QColor(accent.red(), accent.green(), accent.blue(),
                                       m_pressed ? 190 : 130)
                             : (m_lightMode ? QColor(15, 23, 42, 38)
                                            : QColor(255, 255, 255, 42)),
                     1.0));
        p.drawPath(path);
        QPainterPath inner;
        inner.addRoundedRect(body.adjusted(1.0, 1.0, -1.0, -1.0), rad - 1.0, rad - 1.0);
        p.setPen(QPen(m_lightMode ? QColor(255, 255, 255, 160) : QColor(255, 255, 255, 38), 1.0));
        p.drawPath(inner);

        // inward chevron (left handle points right, right handle points left)
        // UI-5: 1.6px stroke to match the unified WgrIcon stroke spec.
        const qreal cx = width() / 2.0 + (m_pressed ? (m_side == Left ? -0.5 : 0.5) : 0.0);
        const qreal cy = height() / 2.0;
        const QColor fg = active ? accent
                                 : (m_lightMode ? QColor(26, 29, 33, 238)
                                                : QColor(240, 243, 247, 238));
        QPen pen(fg, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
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
    }

    void mousePressEvent(QMouseEvent *e) override {
        if (e && e->button() == Qt::LeftButton) {
            m_pressed = true;
            update();
            e->accept();
            return;
        }
        QWidget::mousePressEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e && e->button() == Qt::LeftButton && m_pressed) {
            const bool inside = rect().contains(e->position().toPoint());
            m_pressed = false;
            update();
            e->accept();
            if (inside && onClicked) onClicked();
            return;
        }
        QWidget::mouseReleaseEvent(e);
    }
    void enterEvent(QEnterEvent *e) override { m_hover = true; update(); QWidget::enterEvent(e); }
    void leaveEvent(QEvent *e) override { m_hover = false; m_pressed = false; update(); QWidget::leaveEvent(e); }

private:
    Side m_side;
    bool m_lightMode;
    bool m_hover = false;
    bool m_pressed = false;
};

// ---- 放映模式屏幕左右两侧的 Liquid Glass 翻页条 ----
// UI-5：复用批注栏同款 WgrGlassPanel 材质（WgrSlidePager.qml），深浅主题与批注栏同步；
// 上 1/3 点上一页、中间显示 当前页/总页数、下 1/3 点下一页，中间不翻页。
// 使用独立顶级 Tool 窗口贴在主屏左右边缘垂直居中；不抢焦点，只在放映模式显示。
// 鼠标事件由本容器 QWidget 处理（QML 子视图透明穿透），保持原有翻页热区契约。
class QmlToolbar::SlidePager : public QWidget {
public:
    SlidePager(bool leftSide, bool darkMode, QWidget *parent = nullptr)
        : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                        | Qt::NoDropShadowWindowHint | Qt::WindowDoesNotAcceptFocus),
          m_left(leftSide), m_dark(darkMode) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(54, 168);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
        setToolTip(QStringLiteral("放映翻页：上=上一页，下=下一页"));
        setAccessibleName(QStringLiteral("放映翻页"));
#ifdef Q_OS_WIN
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
#endif
        setProperty("pageText", QStringLiteral("–"));
        m_view = new QQuickWidget(this);
        m_view->setResizeMode(QQuickWidget::SizeViewToRootObject);
        m_view->setClearColor(Qt::transparent);
        m_view->setFocusPolicy(Qt::NoFocus);
        m_view->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_view->setGeometry(rect());
        m_view->setSource(QUrl(QStringLiteral("qrc:/qmlui/WgrSlidePager.qml")));
        connect(m_view, &QQuickWidget::statusChanged, this, [this](QQuickWidget::Status st) {
            if (st == QQuickWidget::Ready) applyVisuals();
        });
        applyVisuals();
    }

    void placeEdge() {
        if (QScreen *s = QGuiApplication::primaryScreen()) {
            const QRect g = s->geometry();
            move(m_left ? g.left() + 2 : g.right() - width() + 1,
                 g.center().y() - height() / 2);
        }
    }

    void setPage(int current, int total) {
        if (m_page == current && m_total == total) return;
        m_page = current;
        m_total = total;
        m_pageText = m_total > 0
                         ? QString::number(m_page) + "/" + QString::number(m_total)
                         : QStringLiteral("–");
        setProperty("pageText", m_pageText);
        applyVisuals();
    }

    void setDarkTheme(bool dark) {
        if (m_dark == dark) return;
        m_dark = dark;
        applyVisuals();
    }

    std::function<void(int)> onFlip;   // +1 下一页 / -1 上一页

protected:
    int zoneAt(const QPointF &p) const {
        const qreal third = height() / 3.0;
        if (p.y() < third) return -1;
        if (p.y() > 2.0 * third) return 1;
        return 0;
    }

    void updateHover(int hoverZone, int pressedZone) {
        if (m_hoverZone == hoverZone && m_pressedZone == pressedZone) return;
        m_hoverZone = hoverZone;
        m_pressedZone = pressedZone;
        applyVisuals();
    }

    void mousePressEvent(QMouseEvent *e) override {
        if (e && e->button() == Qt::LeftButton) {
            const int z = zoneAt(e->position());
            updateHover(z, z);
            e->accept();
            return;
        }
        QWidget::mousePressEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e && e->button() == Qt::LeftButton && m_pressedZone != 0) {
            const int pressed = m_pressedZone;
            const int released = zoneAt(e->position());
            updateHover(released, 0);
            e->accept();
            if (released == pressed && onFlip) onFlip(pressed);
            return;
        }
        QWidget::mouseReleaseEvent(e);
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        updateHover(zoneAt(e->position()), m_pressedZone);
        QWidget::mouseMoveEvent(e);
    }

    void enterEvent(QEnterEvent *e) override {
        updateHover(zoneAt(e->position()), m_pressedZone);
        QWidget::enterEvent(e);
    }

    void leaveEvent(QEvent *e) override {
        updateHover(0, 0);
        QWidget::leaveEvent(e);
    }

private:
    void applyVisuals() {
        if (m_view) {
            if (QQuickItem *root = m_view->rootObject()) {
                root->setProperty("pageText", m_pageText);
                root->setProperty("hoverZone", m_hoverZone);
                root->setProperty("pressedZone", m_pressedZone);
                root->setProperty("darkMode", m_dark);
            }
        }
        update();
    }

    bool m_left = true;
    bool m_dark = true;
    int m_page = 0;
    int m_total = 0;
    int m_hoverZone = 0;
    int m_pressedZone = 0;
    QString m_pageText = QStringLiteral("–");
    QQuickWidget *m_view = nullptr;
};

QmlToolbar::QmlToolbar(QWidget *parent)
    : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                        | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setWindowTitle("LumaInk 工具栏");

    m_bridge = new WgrBridge(this);
    m_bridge->setSettingsPath(QDir(QCoreApplication::applicationDirPath())
                                  .filePath(QStringLiteral("settings.ini")));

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
    connect(m_bridge, &WgrBridge::themeRequested, this, &QmlToolbar::themeRequested);
    connect(m_bridge, &WgrBridge::followSystemThemeRequested, this, &QmlToolbar::followSystemThemeRequested);
    connect(m_bridge, &WgrBridge::darkModeChanged, this, &QmlToolbar::themeChanged);
    // Settings-2：设置中心请求信号转发（桥只发请求，具体落盘/应用由 MainWindow 负责）
    connect(m_bridge, &WgrBridge::glassModeRequested, this, &QmlToolbar::glassModeRequested);
    connect(m_bridge, &WgrBridge::startupCollapsedRequested, this, &QmlToolbar::startupCollapsedRequested);
    connect(m_bridge, &WgrBridge::slideshowAutoRequested, this, &QmlToolbar::slideshowAutoRequested);
    connect(m_bridge, &WgrBridge::defaultToolRequested, this, &QmlToolbar::defaultToolRequested);
    connect(m_bridge, &WgrBridge::penColorRequested, this, &QmlToolbar::settingsColorRequested);
    connect(m_bridge, &WgrBridge::penWidthRequested, this, &QmlToolbar::settingsWidthRequested);
    connect(m_bridge, &WgrBridge::resetPenDefaultsRequested, this, &QmlToolbar::resetPenDefaultsRequested);
    connect(m_bridge, &WgrBridge::resetSettingsRequested, this, &QmlToolbar::resetSettingsRequested);
    connect(m_bridge, &WgrBridge::autoCheckUpdateRequested, this, &QmlToolbar::autoCheckUpdateRequested);
    connect(m_bridge, &WgrBridge::checkUpdateRequested, this, &QmlToolbar::checkUpdateRequested);
    // 收起/展开信号：QML pill 的收起按钮与展开请求都经桥转发
    connect(m_bridge, &WgrBridge::collapseRequested, this, &QmlToolbar::collapse);
    connect(m_bridge, &WgrBridge::expandRequested, this, &QmlToolbar::expand);

    // UI-5：收起箭头配色跟随 WGR 自身 ui/theme（由宿主 setDarkTheme / QML 主题切换同步），
    // 不再读取 Windows 系统 AppsUseLightTheme，避免深色 WGR 出现白色箭头。
    // 两侧收起箭头（独立顶级小窗口，收起态显示，点击展开工具栏）
    m_leftHandle = new EdgeHandle(EdgeHandle::Left, m_lightMode);
    m_rightHandle = new EdgeHandle(EdgeHandle::Right, m_lightMode);
    m_leftHandle->hide();
    m_rightHandle->hide();
    m_leftHandle->onClicked = [this] { expand(); };
    m_rightHandle->onClicked = [this] { expand(); };

    // 放映模式两侧翻页条（UI-5 Liquid Glass：WgrSlidePager.qml 复用 WgrGlassPanel，随主题同步）
    m_pagerLeft = new SlidePager(true, !m_lightMode);
    m_pagerRight = new SlidePager(false, !m_lightMode);
    m_pagerLeft->hide();
    m_pagerRight->hide();
    m_pagerLeft->onFlip = [this](int delta) { emit pageFlipRequested(delta); };
    m_pagerRight->onFlip = [this](int delta) { emit pageFlipRequested(delta); };

    // 几何同步：弹层开合 / 收起展开都会改变 QML 根尺寸
    connect(m_bridge, &WgrBridge::popupChanged, this, &QmlToolbar::syncWindowGeometry);
    connect(m_bridge, &WgrBridge::collapsedChanged, this, &QmlToolbar::syncWindowGeometry);
    connect(m_bridge, &WgrBridge::slideshowChanged, this, &QmlToolbar::syncWindowGeometry);
    // 问题 2：弹层开合时安装/卸载"点击窗口外任意处关闭弹层"监听
    connect(m_bridge, &WgrBridge::popupChanged, this, [this] { updateOutsideClickHook(); });

    // ---- UI-4：GPU Liquid Glass 宿主接线 ----
    // 初始模式：环境变量 WGR_GLASS=auto|on|off 可覆盖（隔离测试用），
    // 正常由 MainWindow 读取 settings.ini ui/glass 后调用 setGlassMode。
    {
        const QString envMode = qEnvironmentVariable("WGR_GLASS").trimmed().toLower();
        if (envMode == QLatin1String("off") || envMode == QLatin1String("on")
            || envMode == QLatin1String("auto"))
            m_glassMode = envMode;
    }
    m_glassWatch = new QTimer(this);
    m_glassWatch->setInterval(100);
    m_glassWatch->setTimerType(Qt::CoarseTimer);
    connect(m_glassWatch, &QTimer::timeout, this, &QmlToolbar::glassWatchTick);
    connect(m_bridge, &WgrBridge::glassRegionsUpdated, this, &QmlToolbar::syncGlassRegions);
    connect(m_bridge, &WgrBridge::darkModeChanged, this, [this](bool dark) {
        m_lightMode = !dark;
        if (m_leftHandle) m_leftHandle->setLightMode(m_lightMode);
        if (m_rightHandle) m_rightHandle->setLightMode(m_lightMode);
        if (m_pagerLeft) m_pagerLeft->setDarkTheme(dark);
        if (m_pagerRight) m_pagerRight->setDarkTheme(dark);
        updateGlassTheme(dark);
    });
    m_bridge->setGlassMode(m_glassMode);
    if (m_glassMode == QLatin1String("off"))
        m_bridge->setGlassBackend(QStringLiteral("pseudo:off"));
}

QmlToolbar::~QmlToolbar() {
    // 先撤掉全局点击监听与事件过滤器，避免析构期间回调触碰已销毁对象
    if (m_outsideAppFilter && QCoreApplication::instance()) {
        QCoreApplication::instance()->removeEventFilter(this);
        m_outsideAppFilter = false;
    }
#ifdef Q_OS_WIN
    if (m_outsideHook) {
        UnhookWindowsHookEx(static_cast<HHOOK>(m_outsideHook));
        m_outsideHook = nullptr;
        if (g_outsideClickOwner == this) g_outsideClickOwner = nullptr;
    }
#endif
    stopAnim();
    if (m_glassWatch) m_glassWatch->stop();
    destroyGlassNow();
    // QML 绑定引用 bridge：先销毁 QML 场景再让 QObject 子对象析构，避免退出期空引用告警
    delete m_view;          // QQuickWidget 及其 QML 引擎先于 WgrBridge 析构
    m_view = nullptr;
    delete m_leftHandle;
    delete m_rightHandle;
    delete m_pagerLeft;
    delete m_pagerRight;
    m_pagerLeft = nullptr;
    m_pagerRight = nullptr;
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
    if (m_pagerLeft) m_pagerLeft->setPage(current, total);
    if (m_pagerRight) m_pagerRight->setPage(current, total);
}

QWidget *QmlToolbar::leftSlidePager() const {
    return m_pagerLeft;
}

QWidget *QmlToolbar::rightSlidePager() const {
    return m_pagerRight;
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
    // 放映时 pill 视觉底缘贴屏幕最下沿；QML 在放映态去掉底部 10px 透明阴影留白
    // （窗口高 66），窗口底边与屏幕底边齐平，避免 GPU 背景采样矩形越界。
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
    syncGlassPresentation();            // 收起后隐藏 GPU 玻璃窗口，采样线程自动暂停
    showHandlesAnimated();              // 两侧贴边箭头淡入接管
}

void QmlToolbar::showAnimated() {
    stopAnim();
    syncWindowGeometry();
    const QRect target = geometry();
    setWindowOpacity(0.0);
    move(target.x(), target.y() + 8);
    show();
    // UI-4：先同步玻璃窗口（若已 live）或启动预热（半透明窗口压在伪玻璃下方，透明度 0）
    syncGlassPresentation();
    if (m_glassMode != QLatin1String("off") && !m_glassLive && !m_glassWarmup
        && !m_glassPermanentFail)
        startGlassWarmup();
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
    connect(fade, &QPropertyAnimation::valueChanged, this, [this] { syncGlassPresentation(); });
    connect(slide, &QPropertyAnimation::valueChanged, this, [this] { syncGlassPresentation(); });
    m_animTargetRect = target;
    m_anim = group;
    connect(group, &QAbstractAnimation::finished, this, [this, group] {
        if (m_anim == group) m_anim = nullptr;
        setWindowOpacity(1.0);
        syncGlassPresentation();
    });
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void QmlToolbar::setSlideshowMode(bool on) {
    if (m_slideshow == on) return;
    m_slideshow = on;
    m_bridge->setSlideshow(on);
    if (m_pagerLeft) {
        if (on) { m_pagerLeft->placeEdge(); m_pagerLeft->show(); m_pagerLeft->raise(); }
        else m_pagerLeft->hide();
    }
    if (m_pagerRight) {
        if (on) { m_pagerRight->placeEdge(); m_pagerRight->show(); m_pagerRight->raise(); }
        else m_pagerRight->hide();
    }
    if (on) {
        // 与 classic Toolbar 对齐：收起状态下进入放映自动展开并贴屏幕底缘，
        // 翻页条位于屏幕左右两侧，与批注栏及“退出放映”同时可用。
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
    connect(fade, &QPropertyAnimation::valueChanged, this, [this] { syncGlassPresentation(); });
    connect(slide, &QPropertyAnimation::valueChanged, this, [this] { syncGlassPresentation(); });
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
    syncGlassPresentation();
    showHandlesAnimated();
}

void QmlToolbar::setAutostart(bool on) {
    m_bridge->setAutostart(on);
}

void QmlToolbar::setDarkTheme(bool dark) {
    m_bridge->setDarkMode(dark);
    // 同值短路时信号不会发出，仍需显式同步边缘箭头与玻璃主题
    m_lightMode = !dark;
    if (m_leftHandle) m_leftHandle->setLightMode(m_lightMode);
    if (m_rightHandle) m_rightHandle->setLightMode(m_lightMode);
    if (m_pagerLeft) m_pagerLeft->setDarkTheme(dark);
    if (m_pagerRight) m_pagerRight->setDarkTheme(dark);
    updateGlassTheme(dark);
}

void QmlToolbar::setFollowSystemTheme(bool enabled) {
    if (m_bridge) m_bridge->setFollowSystemTheme(enabled);
}

void QmlToolbar::setStartupCollapsed(bool collapsed) {
    if (m_bridge) m_bridge->setStartupCollapsed(collapsed);
}

void QmlToolbar::setSlideshowAuto(bool enabled) {
    if (m_bridge) m_bridge->setSlideshowAuto(enabled);
}

void QmlToolbar::setDefaultTool(int tool) {
    if (m_bridge) m_bridge->setDefaultTool(tool);
}

void QmlToolbar::setAutoCheckUpdate(bool enabled) {
    if (m_bridge) m_bridge->setAutoCheckUpdate(enabled);
}

void QmlToolbar::setUpdaterStatus(const QString &status) {
    if (m_bridge) m_bridge->setUpdateStatus(status);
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
    if (m_glass && (m_glassLive || m_glassWarmup)) {
        m_glass->reassertFollow();
        m_glass->alignToTargetNow();
    }
    pin(m_leftHandle);
    pin(m_rightHandle);
    pin(m_pagerLeft);
    pin(m_pagerRight);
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
    // 收起细条：窗口高 16，条底贴窗口底；正常/弹层：qml_toolbar.qml 中 pill 底距根底部 10px；
    // 放映态去掉底部阴影留白，pill 底缘贴窗口底（窗口底边贴屏幕底边）。
    const int rootH = (m_view && m_view->rootObject())
                          ? qRound(m_view->rootObject()->height()) : 76;
    return m_collapsed ? rootH : (m_slideshow ? rootH : qMax(0, rootH - 10));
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
        if (target == m_animTargetRect) {
            syncGlassPresentation();
            return;
        }
        stopAnim();
        setWindowOpacity(1.0);
        if (m_collapsed) {
            // 收起动效进行中根尺寸又变化（弹层高度动画收尾等）：stopAnim 不会触发
            // finished，若不在此完成收起，窗口会停在“已收起但仍可见、箭头未显示”
            // 的中间态。这里直接落位并完成收起。
            setGeometry(target);
            syncGlassPresentation();
            finishCollapse();
            return;
        }
    }
    setGeometry(target);
    syncGlassPresentation();
}

bool QmlToolbar::eventFilter(QObject *watched, QEvent *e) {
    if (watched == m_view && e->type() == QEvent::Resize) {
        // SizeViewToRootObject：view 自动随 QML 根尺寸变化（弹层开合/收起展开），
        // 外层窗口同步为 view 尺寸，位置按 pill 视觉底缘锚点计算
        syncWindowGeometry();
    }
    // 问题 2：弹层打开期间，本应用其它窗口（批注层 / 翻页条 / 收起箭头等）上的
    // 点击或触控按下 → 关闭弹层（事件照常送达，不吞点击）。工具栏窗口内的点击
    // 按屏幕坐标是否落在本窗口内区分；窗口内还要看是否落在可见面板（pill / 弹层）
    // 矩形内，落在透明边距上同样视为“点击外部”。
    if (m_outsideAppFilter && m_bridge && !m_bridge->popupOpen().isEmpty()) {
        const QEvent::Type t = e->type();
        if (t == QEvent::MouseButtonPress || t == QEvent::TouchBegin) {
            QPointF gpos;
            bool hasPos = false;
            if (t == QEvent::MouseButtonPress) {
                gpos = static_cast<QMouseEvent *>(e)->globalPosition();
                hasPos = true;
            } else {
                auto *te = static_cast<QTouchEvent *>(e);
                if (!te->points().isEmpty()) {
                    gpos = te->points().first().globalPosition();
                    hasPos = true;
                }
            }
            bool outside = false;
            if (hasPos) {
                outside = !frameGeometry().contains(gpos.toPoint());
                if (!outside && m_collapsed)
                    outside = true;
                if (!outside) {
                    // 窗口内：落入任一可见面板矩形（m_glassRegions 即 QML 上报的
                    // pill / 弹层逻辑矩形，坐标与 QWidget 逻辑坐标一致）则交给 QML，
                    // 否则属于透明边距 → 关闭弹层。
                    const QPointF local = QPointF(mapFromGlobal(gpos.toPoint()));
                    bool inPanel = false;
                    for (const GlassRegionLogical &r : m_glassRegions) {
                        if (r.rect.contains(local)) { inPanel = true; break; }
                    }
                    if (!inPanel)
                        outside = true;
                }
            }
            if (outside) {
                QMetaObject::invokeMethod(this, [this] {
                    if (m_bridge) m_bridge->closePopup();
                }, Qt::QueuedConnection);
            }
        }
    }
    return QWidget::eventFilter(watched, e);
}

#ifdef Q_OS_WIN
// 问题 2：低级鼠标钩子。弹层打开期间，点击落在工具栏窗口矩形之外（桌面 / 其他应用 /
// PPT 等）即关闭弹层。钩子只观察不拦截（始终 CallNextHookEx），点击原样送达。
LRESULT CALLBACK QmlToolbar::outsideMouseHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && g_outsideClickOwner) {
        const bool buttonDown = (wParam == WM_LBUTTONDOWN || wParam == WM_RBUTTONDOWN
                                 || wParam == WM_MBUTTONDOWN);
        if (buttonDown) {
            const auto *ms = reinterpret_cast<const MSLLHOOKSTRUCT *>(lParam);
            RECT r{};
            HWND hwnd = reinterpret_cast<HWND>(g_outsideClickOwner->winId());
            if (hwnd && GetWindowRect(hwnd, &r)) {
                const bool inside = ms->pt.x >= r.left && ms->pt.x < r.right
                                    && ms->pt.y >= r.top && ms->pt.y < r.bottom;
                if (!inside) {
                    QmlToolbar *owner = g_outsideClickOwner;
                    // 钩子回调内不直接改 QML 状态：投递到事件循环处理
                    QMetaObject::invokeMethod(owner, [owner] {
                        if (owner->m_bridge) owner->m_bridge->closePopup();
                    }, Qt::QueuedConnection);
                }
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}
#endif

void QmlToolbar::updateOutsideClickHook() {
    const bool want = m_bridge && !m_bridge->popupOpen().isEmpty()
                      && isVisible() && !m_collapsed;
#ifdef Q_OS_WIN
    if (want && !m_outsideHook) {
        g_outsideClickOwner = this;
        HHOOK h = SetWindowsHookExW(WH_MOUSE_LL, &QmlToolbar::outsideMouseHookProc,
                                    GetModuleHandleW(nullptr), 0);
        if (h)
            m_outsideHook = static_cast<void *>(h);
    } else if (!want && m_outsideHook) {
        UnhookWindowsHookEx(static_cast<HHOOK>(m_outsideHook));
        m_outsideHook = nullptr;
        if (g_outsideClickOwner == this)
            g_outsideClickOwner = nullptr;
    }
#endif
    if (want && !m_outsideAppFilter) {
        if (QCoreApplication::instance()) {
            QCoreApplication::instance()->installEventFilter(this);
            m_outsideAppFilter = true;
        }
    } else if (!want && m_outsideAppFilter) {
        if (QCoreApplication::instance())
            QCoreApplication::instance()->removeEventFilter(this);
        m_outsideAppFilter = false;
    }
}

void QmlToolbar::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    if (m_view) m_view->setGeometry(rect());
    syncGlassPresentation();
}

void QmlToolbar::moveEvent(QMoveEvent *e) {
    QWidget::moveEvent(e);
    syncGlassPresentation();
}

// ===================== UI-4：实时 GPU Liquid Glass 宿主管理 =====================

void QmlToolbar::logGlass(const QString &msg) {
    const QString line = QStringLiteral("%1  [glass-ui4] %2")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), msg);
    qInfo().noquote() << line;
    QFile f(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("wgr-glass.log")));
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream ts(&f);
        ts << line << "\n";
    }
}

void QmlToolbar::setGlassMode(const QString &mode) {
    QString m = mode.trimmed().toLower();
    const QString env = qEnvironmentVariable("WGR_GLASS").trimmed().toLower();
    if (env == QLatin1String("off") || env == QLatin1String("on")
        || env == QLatin1String("auto"))
        m = env;
    if (m != QLatin1String("auto") && m != QLatin1String("on") && m != QLatin1String("off")) {
        logGlass(QStringLiteral("invalid ui/glass=%1 → auto").arg(mode));
        m = QStringLiteral("auto");
    }
    if (m_bridge) m_bridge->setGlassMode(m);   // 设置中心显示当前生效模式（含环境覆盖）
    if (m_glassMode == m)
        return;
    logGlass(QStringLiteral("mode %1 → %2").arg(m_glassMode, m));
    m_glassMode = m;
    m_glassPermanentFail = false;
    m_glassFallbackReason.clear();
    if (m_glassWatch) m_glassWatch->stop();
    m_glassLive = false;
    m_glassWarmup = false;
    destroyGlassNow();
    if (m_bridge) m_bridge->setLiveBackdrop(false);
    if (m_glassMode == QLatin1String("off")) {
        if (m_bridge) m_bridge->setGlassBackend(QStringLiteral("pseudo:off"));
        return;
    }
    if (m_bridge) m_bridge->setGlassBackend(QStringLiteral("gpu-pending"));
    if (isVisible() && !m_collapsed)
        startGlassWarmup();
}

bool QmlToolbar::glassGlOk() const {
    return m_glass && m_glass->glOk();
}

QString QmlToolbar::glassGlInfo() const {
    return m_glass ? m_glass->glInfo() : QString();
}

QString QmlToolbar::glassBackend() const {
    return m_bridge ? m_bridge->glassBackend() : QString();
}

int QmlToolbar::glassRegionCount() const {
    return m_glass ? m_glass->regionCount() : 0;
}

QImage QmlToolbar::glassGrabFramebuffer() {
    return m_glass ? m_glass->grabFramebuffer() : QImage();
}

void QmlToolbar::setGlassTestBackdropWindow(WId hwnd) {
    m_testCaptureHwnd = static_cast<quintptr>(hwnd);
    if (m_glass)
        m_glass->setCaptureWindow(reinterpret_cast<HWND>(m_testCaptureHwnd));
    logGlass(QStringLiteral("test backdrop hwnd=%1").arg(m_testCaptureHwnd, 0, 16));
}

void QmlToolbar::syncGlassRegions(const QVariantList &regions) {
    QVector<GlassRegionLogical> rs;
    rs.reserve(regions.size());
    for (const QVariant &v : regions) {
        const QVariantMap map = v.toMap();
        const double x = map.value(QStringLiteral("x")).toDouble();
        const double y = map.value(QStringLiteral("y")).toDouble();
        const double w = map.value(QStringLiteral("w")).toDouble();
        const double h = map.value(QStringLiteral("h")).toDouble();
        const double r = map.value(QStringLiteral("r"), 18.0).toDouble();
        const double op = map.value(QStringLiteral("opacity"), 1.0).toDouble();
        if (w <= 0.0 || h <= 0.0) continue;
        rs.push_back(GlassRegionLogical{QRectF(x, y, w, h), qMax(0.0, r), qBound(0.0, op, 1.0)});
    }
    m_glassRegions = rs;
    if (m_glass)
        m_glass->setGlassRegions(m_glassRegions);
}

void QmlToolbar::updateGlassTheme(bool dark) {
    if (m_glass)
        m_glass->setThemeDark(dark);
}

void QmlToolbar::startGlassWarmup() {
    if (m_glassLive || m_glassWarmup)
        return;
    if (m_glassMode == QLatin1String("off")) {
        if (m_bridge) m_bridge->setGlassBackend(QStringLiteral("pseudo:off"));
        return;
    }
    if (m_glassPermanentFail)
        return;
    if (!isVisible() || m_collapsed)
        return;
    m_glassFallbackReason.clear();
    m_glassWarmupStartMs = QDateTime::currentMSecsSinceEpoch();
    m_glassWarmup = true;
    if (m_bridge) {
        m_bridge->setLiveBackdrop(false);   // 预热期间保持伪玻璃可见，避免黑块/透明闪动
        m_bridge->setGlassBackend(QStringLiteral("gpu-warmup"));
    }

    if (qEnvironmentVariableIsSet("WGR_GLASS_FORCE_TIMEOUT")) {
        // 测试钩子：模拟 GL 初始化/首帧永不就绪，由 2.5s 看门狗自动回退伪玻璃
        logGlass(QStringLiteral("warmup started (forced timeout hook)"));
        m_glassWatch->start();
        return;
    }

    if (!m_glass) {
        m_glass = new GlassBackdropWindow;
        m_glass->setFollowTarget(reinterpret_cast<HWND>(winId()));
        m_glass->setFollowMode(GlassBackdropWindow::FollowMode::ExactWindow);
        m_glass->setThemeDark(m_bridge ? m_bridge->darkMode() : true);
        if (m_testCaptureHwnd)
            m_glass->setCaptureWindow(reinterpret_cast<HWND>(m_testCaptureHwnd));
        if (!m_glassRegions.isEmpty())
            m_glass->setGlassRegions(m_glassRegions);
        connect(m_glass, &GlassBackdropWindow::glReady, this,
                [this](bool ok, const QString &info) {
            logGlass(QStringLiteral("glReady ok=%1 info=%2").arg(ok).arg(info));
            if (!ok)
                fallbackToPseudo(QStringLiteral("GL 初始化失败: %1").arg(info), true);
        });
        // 先设成工具栏几何、窗口透明度 0 并示于工具栏下方预热；此阶段用户只看到 QML 伪玻璃
        m_glass->setWindowOpacity(0.0);
        m_glass->setGeometry(geometry());
    }

    logGlass(QStringLiteral("warmup start: mode=%1 geom=%2x%3@(%4,%5) testCapture=%6")
                 .arg(m_glassMode).arg(geometry().width()).arg(geometry().height())
                 .arg(geometry().x()).arg(geometry().y())
                 .arg(m_testCaptureHwnd, 0, 16));
    m_glass->start(30);
    if (!m_glass || !m_glassWarmup || m_glassLive)
        return;   // glReady(false) 可能已在 start 内同步触发回退
    syncGlassPresentation();
    m_glassWatch->start();
}

void QmlToolbar::activateGlassLive() {
    if (!m_glass || m_glassLive)
        return;
    m_glass->setThemeDark(m_bridge ? m_bridge->darkMode() : true);
    // 先让玻璃窗口以当前工具栏透明度就位，再切换 QML liveBackdrop 隐藏伪材质层：
    // 顺序保证不出现"既无玻璃也无 tint"的透明闪烁或黑块。
    if (m_glass->isVisible()) {
        m_glass->setWindowOpacity(windowOpacity());
        m_glass->alignToTargetNow();
    }
    m_glassLive = true;
    m_glassWarmup = false;
    m_glassPermanentFail = false;
    const BackdropSource::Stats st = m_glass->backdropStats();
    m_lastGlassSampleCount = st.sampleCount;
    m_glassLastOkMs = QDateTime::currentMSecsSinceEpoch();
    if (m_bridge) {
        m_bridge->setLiveBackdrop(true);
        m_bridge->setGlassBackend(QStringLiteral("gpu"));
    }
    syncGlassPresentation();
    logGlass(QStringLiteral("ACTIVE: %1 | regions=%2 samples=%3 avgSampleMs=%4 paintMs=%5")
                 .arg(m_glass->glInfo()).arg(m_glass->regionCount())
                 .arg(st.sampleCount).arg(st.avgSampleMs, 0, 'f', 2)
                 .arg(m_glass->paintMsAvg(), 0, 'f', 2));
}

void QmlToolbar::fallbackToPseudo(const QString &reason, bool permanent) {
    const bool wasLive = m_glassLive;
    m_glassFallbackReason = reason;
    m_glassLive = false;
    m_glassWarmup = false;
    m_glassPermanentFail = permanent;
    if (m_glassWatch) m_glassWatch->stop();
    if (m_bridge) {
        if (wasLive || m_bridge->liveBackdrop()) m_bridge->setLiveBackdrop(false);
        m_bridge->setGlassBackend(QStringLiteral("pseudo-fallback"));
    }
    logGlass(QStringLiteral("FALLBACK: %1").arg(reason));
    if (m_glass)
        scheduleDestroyGlass();
}

void QmlToolbar::destroyGlassNow() {
    if (!m_glass)
        return;
    m_glass->stop();
    m_glass->hide();
    m_glass->releaseGlResources();
    delete m_glass;
    m_glass = nullptr;
}

void QmlToolbar::scheduleDestroyGlass() {
    QTimer::singleShot(0, this, [this] {
        if (!m_glass) return;
        if (!m_glassLive && !m_glassWarmup)
            destroyGlassNow();
    });
}

void QmlToolbar::syncGlassPresentation() {
    if (!m_glass)
        return;
    if (!m_glassLive && !m_glassWarmup)
        return;
    if (m_glassWarmup && !m_glassLive) {
        // 收起动效期间窗口仍可见，但预热层保持透明度 0；finishCollapse() 隐藏工具栏后同步隐藏
        const bool show = isVisible();
        if (show) {
            if (!m_glass->isVisible()) m_glass->show();
            m_glass->setWindowOpacity(0.0);   // 预热阶段完全透明，仅渲染到层级表面
            m_glass->alignToTargetNow();
        } else if (m_glass->isVisible()) {
            m_glass->hide();
        }
        return;
    }
    // live：与工具栏同显隐、同位置、同透明度（展开/收起动效逐帧同步）
    const bool show = isVisible();
    if (show) {
        if (!m_glass->isVisible()) m_glass->show();
        m_glass->setWindowOpacity(windowOpacity());
        m_glass->alignToTargetNow();
    } else if (m_glass->isVisible()) {
        m_glass->hide();
    }
}

void QmlToolbar::glassWatchTick() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_glassWarmup) {
        if (!isVisible() || m_collapsed) {
            m_glassWarmupStartMs = now;   // 收起期间不计超时
            return;
        }
        const qint64 elapsed = now - m_glassWarmupStartMs;
        if (qEnvironmentVariableIsSet("WGR_GLASS_FORCE_TIMEOUT")) {
            if (elapsed >= 2500)
                fallbackToPseudo(QStringLiteral("GL 初始化/首帧超时 2.5s（测试钩子）"), true);
            return;
        }
        if (m_glass && m_glass->glOk()) {
            const BackdropSource::Stats st = m_glass->backdropStats();
            if (st.sampleCount >= 2 && st.lastOk && m_glass->paintMsAvg() > 0.0) {
                activateGlassLive();
                return;
            }
        }
        if (elapsed >= 2500) {
            QString why = QStringLiteral("GL 初始化或背景采样超时 2.5s");
            if (m_glass) {
                if (!m_glass->glOk())
                    why = QStringLiteral("GL 初始化超时 2.5s");
                else
                    why = QStringLiteral("背景采样无有效帧 2.5s: %1")
                              .arg(m_glass->backdropStats().lastError);
            }
            fallbackToPseudo(why, true);
        }
        return;
    }
    if (m_glassLive && m_glass) {
        if (!isVisible() || m_collapsed) {
            m_glassLastOkMs = now;   // 收起隐藏期间采样线程暂停，不计入丢失
            return;
        }
        const BackdropSource::Stats st = m_glass->backdropStats();
        if (st.lastOk && st.sampleCount != m_lastGlassSampleCount) {
            m_lastGlassSampleCount = st.sampleCount;
            m_glassLastOkMs = now;
        }
        if (now - m_glassLastOkMs > 1800) {
            fallbackToPseudo(QStringLiteral("背景采样丢失超过 1.8s: %1")
                                 .arg(st.lastError), true);
        }
        return;
    }
    if (m_glassWatch) m_glassWatch->stop();
}
