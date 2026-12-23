// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
#include "Toolbar.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <QAbstractAnimation>
#include <QButtonGroup>
#include <QColorDialog>
#include <QDateTime>
#include <QDir>
#include <QEasingCurve>
#include <QEnterEvent>
#include <QFile>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QResizeEvent>
#include <QScreen>
#include <QSlider>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <functional>

#include "glass/GlassBackdropWindow.h"

// 液态玻璃：半透明白色渐变 + 1px 高光边 + 顶部镜面反光线 + 柔和投影
static const char *kGlassStyle = R"(
QFrame#glass {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                                stop:0 rgba(255,255,255,196), stop:1 rgba(255,255,255,140));
    border: 1px solid rgba(255,255,255,150);
    border-radius: 18px;
}
QFrame#glare { background: rgba(255,255,255,180); border: none; }
QFrame[sep="true"] { background: rgba(0,0,0,28); min-width: 1px; max-width: 1px; }
QFrame#seg { background: rgba(0,0,0,26); border-radius: 14px; }
QFrame#indicator { background: rgba(47,123,255,236); border-radius: 12px; }
QToolButton { background: transparent; color: #1D1D1F; border: none; border-radius: 13px;
              padding: 5px 12px; font-family: "Microsoft YaHei UI"; font-size: 12px; }
QToolButton:hover { background: rgba(255,255,255,150); }
QToolButton:pressed { background: rgba(0,0,0,24); }
QToolButton:checked { background: transparent; color: #FFFFFF; }
QToolButton:disabled { color: rgba(0,0,0,70); }
QToolButton[swatch="true"] { padding: 0; border-radius: 11px; min-width: 22px; max-width: 22px;
                             min-height: 22px; max-height: 22px; border: 2px solid rgba(255,255,255,0); }
QToolButton[swatch="true"]:hover { border: 2px solid rgba(255,255,255,140); }
QToolButton[swatch="true"]:checked { border: 2px solid #FFFFFF; }
QSlider::groove:horizontal { height: 4px; background: rgba(0,0,0,36); border-radius: 2px; }
QSlider::sub-page:horizontal { background: rgba(47,123,255,200); border-radius: 2px; }
QSlider::handle:horizontal { width: 16px; margin: -6px 0; border-radius: 8px; background: #FFFFFF;
                             border: 1px solid rgba(0,0,0,40); }
QLabel { color: rgba(0,0,0,125); font-family: "Microsoft YaHei UI"; font-size: 11px; }
)";

// GPU 玻璃模式下对 #glass 面板的覆盖样式：底色近乎全透明，让身后的 GPU 液态玻璃
// 透出模糊/折射效果；其余控件样式仍沿用 kGlassStyle 全套（只覆盖面板底与描边）。
// 关闭/降级玻璃时恢复 kGlassStyle 原样（fallback 路径）。
static const char *kGlassModePanelOverride = R"(
QFrame#glass { background: rgba(255,255,255,30); border: 1px solid rgba(255,255,255,64); }
)";

// 玻璃降级原因记录（exe 目录 wgr-glass.log；仅在失败时写入，正常启动零 IO）
static void logGlassFallback(const QString &reason) {
    QFile f(QDir(QCoreApplication::applicationDirPath()).filePath("wgr-glass.log"));
    if (!f.open(QIODevice::Append | QIODevice::Text)) return;
    QTextStream(&f) << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss")
                    << "  GPU 玻璃降级: " << reason << "\n";
}

// 让悬浮窗口点击时不抢焦点：触摸/鼠标点翻页条、工具栏都不会把放映窗口踢到后台，
// 批注层的键盘焦点（Esc/翻页笔/快捷键）也保持稳定
#ifdef Q_OS_WIN
static void makeNoActivate(QWidget *w) {
    if (!w) return;
    const HWND hwnd = reinterpret_cast<HWND>(w->winId());
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// 工具栏自身加入 WDA_EXCLUDEFROMCAPTURE：GPU 玻璃铺在工具栏正后方，玻璃的
// BitBlt 桌面采样若不含此排除，会把工具栏 QSS 像素采进背景形成逐帧叠加反馈；
// Phase 2 已实测 WDA 在 BitBlt 路径真实生效（test/phase2 证据）
static void setSelfCaptureExcluded(QWidget *w, bool on) {
    if (!w) return;
    SetWindowDisplayAffinity(reinterpret_cast<HWND>(w->winId()),
                             on ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
}
#endif

// 屏幕左右边缘的“向内小箭头”：工具栏收起后显示，点一下即可从底部淡入恢复
class EdgeHandle : public QWidget {
public:
    EdgeHandle(const QString &arrow, QWidget *parent)
        : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                        | Qt::NoDropShadowWindowHint) {
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(22, 88);
        setCursor(Qt::PointingHandCursor);
        setToolTip("点击展开 WGR 工具栏");
        m_arrow = arrow;
    }

    void placeEdge(bool leftSide) {
        if (QScreen *s = QGuiApplication::primaryScreen()) {
            const QRect g = s->geometry();
            move(leftSide ? g.left() : g.right() - width() + 1, g.center().y() - height() / 2);
        }
    }

    std::function<void()> onClicked;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), 11, 11);
        QColor bg = m_hover ? QColor(40, 44, 54, 215) : QColor(24, 26, 32, 175);
        p.fillPath(path, bg);
        p.setPen(QPen(QColor(255, 255, 255, m_hover ? 150 : 80), 1));
        p.drawPath(path);
        p.setPen(QColor(255, 255, 255, m_hover ? 240 : 200));
        QFont f = p.font();
        f.setPixelSize(15);
        f.setBold(true);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, m_arrow);
    }

    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && onClicked) onClicked();
    }

    void enterEvent(QEnterEvent *) override { m_hover = true; update(); }
    void leaveEvent(QEvent *) override { m_hover = false; update(); }

private:
    QString m_arrow;
    bool m_hover = false;
};

// Office 放映模式：屏幕左右两侧的竖排翻页条——上 1/3 点上一页，中间显示 当前页/总页数，下 1/3 点下一页
class SlidePager : public QWidget {
public:
    SlidePager(bool leftSide, QWidget *parent)
        : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                        | Qt::NoDropShadowWindowHint),
          m_left(leftSide) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_NoSystemBackground);
        setFixedSize(54, 168);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
        setToolTip("放映翻页：上=上一页，下=下一页");
    }

    void placeEdge() {
        if (QScreen *s = QGuiApplication::primaryScreen()) {
            const QRect g = s->geometry();
            move(m_left ? g.left() + 2 : g.right() - width() + 1,
                 g.center().y() - height() / 2);
        }
    }

    void setPage(int current, int total) {
        m_page = current;
        m_total = total;
        update();
    }

    std::function<void(int)> onFlip;   // +1 下一页 / -1 上一页

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(2, 2, -2, -2);
        // 液态玻璃底：白色半透明纵向渐变 + 白描边 + 顶部反光线，与工具栏同风格
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0.0, QColor(255, 255, 255, 200));
        g.setColorAt(1.0, QColor(255, 255, 255, 145));
        QPainterPath path;
        path.addRoundedRect(r, 14, 14);
        p.fillPath(path, g);
        p.setPen(QPen(QColor(255, 255, 255, 150), 1));
        p.drawPath(path);
        p.setPen(QPen(QColor(255, 255, 255, 180), 1));
        p.drawLine(QPointF(r.left() + 10, r.top() + 1.5), QPointF(r.right() - 10, r.top() + 1.5));
        const qreal zone = r.height() / 3.0;

        // 玻璃底上控件与数显一律黑色
        QFont f = p.font();
        f.setPixelSize(19);
        f.setBold(true);
        p.setFont(f);
        p.setPen(QColor(0, 0, 0, m_hoverUp ? 255 : 195));
        p.drawText(QRectF(r.left(), r.top(), r.width(), zone), Qt::AlignCenter, "▲");
        p.setPen(QColor(0, 0, 0, m_hoverDown ? 255 : 195));
        p.drawText(QRectF(r.left(), r.top() + 2 * zone, r.width(), zone), Qt::AlignCenter, "▼");

        // 中间页码
        p.setPen(QPen(QColor(0, 0, 0, 55), 1));
        p.drawLine(QPointF(r.left() + 8, r.top() + zone), QPointF(r.right() - 8, r.top() + zone));
        p.drawLine(QPointF(r.left() + 8, r.top() + 2 * zone), QPointF(r.right() - 8, r.top() + 2 * zone));
        p.setPen(QColor(0, 0, 0, 235));
        QFont f2 = p.font();
        f2.setPixelSize(13);
        f2.setBold(false);
        p.setFont(f2);
        p.drawText(QRectF(r.left(), r.top() + zone, r.width(), zone), Qt::AlignCenter,
                   m_total > 0 ? QString::number(m_page) + "/" + QString::number(m_total)
                               : QStringLiteral("–"));
    }

    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton) return;
        const qreal third = height() / 3.0;
        if (e->position().y() < third) {
            if (onFlip) onFlip(-1);
        } else if (e->position().y() > 2 * third) {
            if (onFlip) onFlip(1);
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        const qreal third = height() / 3.0;
        const bool up = e->position().y() < third;
        const bool down = e->position().y() > 2 * third;
        if (up != m_hoverUp || down != m_hoverDown) {
            m_hoverUp = up;
            m_hoverDown = down;
            update();
        }
    }

    void enterEvent(QEnterEvent *) override { m_hoverUp = m_hoverDown = false; update(); }
    void leaveEvent(QEvent *) override { m_hoverUp = m_hoverDown = false; update(); }

private:
    bool m_left = true;
    int m_page = 0;
    int m_total = 0;
    bool m_hoverUp = false;
    bool m_hoverDown = false;
};

Toolbar::Toolbar(QWidget *parent)
    : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                        | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setWindowTitle("WGR 工具栏");
    setMouseTracking(true);

    // 外层留白给投影使用
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(22, 18, 22, 26);
    outer->setSpacing(0);

    m_panel = new QFrame(this);
    m_panel->setObjectName("glass");
    m_panel->setStyleSheet(kGlassStyle);
    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(28);
    shadow->setOffset(0, 6);
    shadow->setColor(QColor(0, 0, 0, 90));
    m_panel->setGraphicsEffect(shadow);
    outer->addWidget(m_panel);

    auto *panelLay = new QVBoxLayout(m_panel);
    panelLay->setContentsMargins(10, 1, 10, 6);
    panelLay->setSpacing(0);

    // 顶部镜面反光线
    auto *glareRow = new QHBoxLayout;
    glareRow->setContentsMargins(20, 0, 20, 0);
    auto *glare = new QFrame;
    glare->setObjectName("glare");
    glare->setFixedHeight(1);
    glareRow->addWidget(glare);
    panelLay->addLayout(glareRow);

    auto *lay = new QHBoxLayout;
    lay->setContentsMargins(6, 2, 6, 0);
    lay->setSpacing(3);
    panelLay->addLayout(lay);

    m_toolGroup = new QButtonGroup(this);
    m_toolGroup->setExclusive(true);
    connect(m_toolGroup, &QButtonGroup::idClicked, this, &Toolbar::toolSelected);

    // 工具分段控件：内凹轨道 + 可滑动的蓝色胶囊指示条
    m_toolContainer = new QFrame(m_panel);
    m_toolContainer->setObjectName("seg");
    auto *segLay = new QHBoxLayout(m_toolContainer);
    segLay->setContentsMargins(3, 3, 3, 3);
    segLay->setSpacing(2);
    m_indicator = new QFrame(m_toolContainer);
    m_indicator->setObjectName("indicator");
    m_indicator->setAttribute(Qt::WA_TransparentForMouseEvents);

    QToolButton *btnCursor = makeToolButton("鼠标", Tool::Cursor, "鼠标模式：批注层穿透，正常操作其他程序（Ctrl+Alt+D 切换）");
    QToolButton *btnPen = makeToolButton("画笔", Tool::Pen, "画笔（Ctrl+Alt+D 切换批注）");
    QToolButton *btnHl = makeToolButton("荧光笔", Tool::Highlighter, "荧光笔：半透明高亮");
    QToolButton *btnEraser = makeToolButton("橡皮", Tool::Eraser, "橡皮擦：整笔删除，可撤销");
    for (QToolButton *b : {btnCursor, btnPen, btnHl, btnEraser}) {
        b->setFocusPolicy(Qt::NoFocus);
        segLay->addWidget(b);
        b->raise();
    }
    m_indicator->lower();
    btnCursor->setChecked(true);
    lay->addWidget(m_toolContainer);

    m_undoBtn = makeActionButton("撤销", "撤销 (Ctrl+Z)");
    m_redoBtn = makeActionButton("重做", "重做 (Ctrl+Y)");
    QToolButton *btnClear = makeActionButton("清屏", "清空全部批注 (Delete)，可撤销");
    m_undoBtn->setEnabled(false);
    m_redoBtn->setEnabled(false);
    connect(m_undoBtn, &QToolButton::clicked, this, &Toolbar::undoRequested);
    connect(m_redoBtn, &QToolButton::clicked, this, &Toolbar::redoRequested);
    connect(btnClear, &QToolButton::clicked, this, &Toolbar::clearRequested);

    lay->addWidget(makeSeparator());
    for (QToolButton *b : {m_undoBtn, m_redoBtn, btnClear}) {
        b->setFocusPolicy(Qt::NoFocus);
        lay->addWidget(b);
    }
    lay->addWidget(makeSeparator());
    for (const char *c : {"#FF3B30", "#FF9F0A", "#FFD60A", "#30D158", "#0A84FF", "#FFFFFF", "#000000"})
        lay->addWidget(makeColorButton(QColor(c)));
    m_moreColor = makeActionButton("…", "自定义颜色");
    m_moreColor->setFocusPolicy(Qt::NoFocus);
    connect(m_moreColor, &QToolButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_color, this, "选择画笔颜色");
        if (c.isValid()) {
            m_color = c;
            refreshColorHighlight();
            emit colorSelected(c);
        }
    });
    lay->addWidget(m_moreColor);
    lay->addWidget(makeSeparator());
    auto *widthLabel = new QLabel("粗细");
    lay->addWidget(widthLabel);
    m_widthSlider = new QSlider(Qt::Horizontal);
    m_widthSlider->setRange(1, 20);
    m_widthSlider->setValue(4);
    m_widthSlider->setFixedWidth(96);
    m_widthSlider->setToolTip("画笔粗细");
    m_widthSlider->setFocusPolicy(Qt::NoFocus);
    connect(m_widthSlider, &QSlider::valueChanged, this, [this](int v) {
        emit widthSelected(qreal(v));
    });
    lay->addWidget(m_widthSlider);
    // 最右端按钮按模式替换：普通=收起，放映=退出放映（同位互斥，放映中不提供收起）
    QToolButton *btnCollapse = makeActionButton("收起", "收起工具栏：屏幕左右两侧边缘可重新展开");
    btnCollapse->setFocusPolicy(Qt::NoFocus);
    connect(btnCollapse, &QToolButton::clicked, this, &Toolbar::collapse);
    lay->addWidget(btnCollapse);
    m_collapseBtn = btnCollapse;
    m_exitShowBtn = makeActionButton("退出放映", "结束 PowerPoint 放映（相当于按 Esc）");
    m_exitShowBtn->setFocusPolicy(Qt::NoFocus);
    m_exitShowBtn->hide();
    connect(m_exitShowBtn, &QToolButton::clicked, this, &Toolbar::exitSlideshowRequested);
    lay->addWidget(m_exitShowBtn);
    // WGR 本体的退出只走托盘右键菜单，工具栏不设退出按钮（投影场景极易误点）

    refreshColorHighlight();

    // 屏幕两侧的向内箭头（收起时显示）
    m_leftHandle = new EdgeHandle("›", this);
    m_rightHandle = new EdgeHandle("‹", this);
    m_leftHandle->onClicked = [this] { expand(); };
    m_rightHandle->onClicked = [this] { expand(); };

    // Office 放映模式的屏幕两侧翻页条（▲ / 当前页/总页数 / ▼）
    m_pagerLeft = new SlidePager(true, this);
    m_pagerRight = new SlidePager(false, this);
    m_pagerLeft->onFlip = [this](int d) { emit pageFlipRequested(d); };
    m_pagerRight->onFlip = [this](int d) { emit pageFlipRequested(d); };

#ifdef Q_OS_WIN
    // 工具栏、箭头、翻页条全部设为不抢焦点窗口：点击时放映画面与批注层焦点保持稳定
    makeNoActivate(this);
    makeNoActivate(m_leftHandle);
    makeNoActivate(m_rightHandle);
    makeNoActivate(m_pagerLeft);
    makeNoActivate(m_pagerRight);
#endif
}

QToolButton *Toolbar::makeToolButton(const QString &text, Tool tool, const QString &tip) {
    auto *b = new QToolButton(m_toolContainer);
    b->setText(text);
    b->setCheckable(true);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    m_toolGroup->addButton(b, static_cast<int>(tool));
    m_toolButtons.insert(static_cast<int>(tool), b);
    return b;
}

QToolButton *Toolbar::makeActionButton(const QString &text, const QString &tip) {
    auto *b = new QToolButton(m_panel);
    b->setText(text);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QFrame *Toolbar::makeSeparator() {
    auto *s = new QFrame(m_panel);
    s->setProperty("sep", true);
    s->setFrameShape(QFrame::VLine);
    s->setFixedWidth(1);
    return s;
}

QToolButton *Toolbar::makeColorButton(const QColor &c) {
    auto *b = new QToolButton(m_panel);
    b->setProperty("swatch", true);
    b->setCheckable(true);
    b->setAutoExclusive(true);
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(c.name());
    b->setStyleSheet(QString("QToolButton { background: %1; }").arg(c.name()));
    m_colorButtons.insert(b, c);
    if (c == m_color) b->setChecked(true);
    connect(b, &QToolButton::clicked, this, [this, c] {
        m_color = c;
        emit colorSelected(c);
    });
    return b;
}

void Toolbar::refreshColorHighlight() {
    for (auto it = m_colorButtons.begin(); it != m_colorButtons.end(); ++it)
        it.key()->setChecked(it.value() == m_color);
}

void Toolbar::positionIndicator(bool animate) {
    QToolButton *b = m_toolButtons.value(static_cast<int>(m_active));
    if (!b) return;
    const QRect target = b->geometry();
    if (m_indicator->geometry() != target) {
        if (animate) {
            auto *a = new QPropertyAnimation(m_indicator, "geometry", this);
            a->setDuration(180);
            a->setEasingCurve(QEasingCurve::OutCubic);
            a->setEndValue(target);
            a->start(QAbstractAnimation::DeleteWhenStopped);
        } else {
            m_indicator->setGeometry(target);
        }
    }
    m_indicator->lower();
    for (QToolButton *btn : m_toolButtons) btn->raise();
}

void Toolbar::setActive(Tool t) {
    m_active = t;
    if (auto *b = m_toolGroup->button(static_cast<int>(t))) b->setChecked(true);
    positionIndicator(true);
}

void Toolbar::setColor(const QColor &c) {
    m_color = c;
    refreshColorHighlight();
}

void Toolbar::setWidth(qreal w) {
    if (!m_widthSlider) return;
    m_widthSlider->blockSignals(true);
    m_widthSlider->setValue(int(w));
    m_widthSlider->blockSignals(false);
}

void Toolbar::setUndoRedo(bool undo, bool redo) {
    if (m_undoBtn) m_undoBtn->setEnabled(undo);
    if (m_redoBtn) m_redoBtn->setEnabled(redo);
}

QPoint Toolbar::bottomCenterPos() const {
    QScreen *s = QGuiApplication::primaryScreen();
    if (!s) return pos();
    // availableGeometry 的底部即任务栏上沿；窗口底部 26px 是投影留白
    const QRect a = s->availableGeometry();
    return QPoint(a.center().x() - width() / 2, a.bottom() + 1 - 10 - height() + 26);
}

QPoint Toolbar::bottomEdgePos() const {
    QScreen *s = QGuiApplication::primaryScreen();
    if (!s) return pos();
    // 放映时全屏无任务栏：让玻璃面板底边紧贴屏幕最下沿
    const QRect g = s->geometry();
    return QPoint(g.center().x() - width() / 2, g.bottom() - height() + 26);
}

void Toolbar::placeBottomCenter() {
    adjustSize();
    move(bottomCenterPos());
}

void Toolbar::placeBottomEdge() {
    adjustSize();
    move(bottomEdgePos());
}

void Toolbar::syncLayout() {
    // 布局失效是异步的：显式失效并同步激活后，adjustSize 才能拿到正确尺寸，
    // 否则收起/展开后窗口可能被拉伸、按钮和指示条错位
    if (layout()) {
        layout()->invalidate();
        layout()->activate();
    }
    adjustSize();
}

void Toolbar::slideTo(const QPoint &target) {
    if (pos() == target) return;
    auto *a = new QPropertyAnimation(this, "pos", this);
    a->setDuration(320);
    a->setEndValue(target);
    a->setEasingCurve(QEasingCurve::OutCubic);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void Toolbar::setSlideshowMode(bool on) {
    if (on == m_slideshow) return;
    m_slideshow = on;
    if (on && !m_hasNormalPos) {
        m_normalPos = m_collapsed ? m_posBeforeCollapse : pos();
        m_hasNormalPos = true;
    }
    // 最右端按钮同位替换：普通模式显示"收起"，放映模式显示"退出放映"
    if (m_collapseBtn) m_collapseBtn->setVisible(!on);
    if (m_exitShowBtn) m_exitShowBtn->setVisible(on);
    if (m_pagerLeft) {
        if (on) {
            m_pagerLeft->placeEdge();
            m_pagerLeft->show();
            m_pagerLeft->raise();
        } else {
            m_pagerLeft->hide();
        }
    }
    if (m_pagerRight) {
        if (on) {
            m_pagerRight->placeEdge();
            m_pagerRight->show();
            m_pagerRight->raise();
        } else {
            m_pagerRight->hide();
        }
    }
    if (m_collapsed) {
        // 收起状态下只更新状态，展开时按最新模式重新定位
        if (!on) m_hasNormalPos = false;
        m_modeChanged = true;
        // 收起中进入放映：自动展开贴底，保证翻页条与批注栏（含退出放映）同时可用
        if (on) expand();
        return;
    }
    // 布局失效是异步的：等事件循环处理完 LayoutRequest，再按新宽度调整尺寸并定位。
    QTimer::singleShot(0, this, [this, on] {
        syncLayout();
        if (on) {
            slideTo(bottomEdgePos());
            raise();
        } else {
            m_hasNormalPos = false;
            // 放映结束后自动贴边收起，屏幕两侧箭头可随时展开
            collapse();
            m_posBeforeCollapse = bottomCenterPos();
        }
    });
}

void Toolbar::showHandles() {
    if (m_leftHandle) {
        m_leftHandle->placeEdge(true);
        m_leftHandle->show();
        m_leftHandle->raise();
    }
    if (m_rightHandle) {
        m_rightHandle->placeEdge(false);
        m_rightHandle->show();
        m_rightHandle->raise();
    }
}

void Toolbar::hideHandles() {
    if (m_leftHandle) m_leftHandle->hide();
    if (m_rightHandle) m_rightHandle->hide();
}

void Toolbar::enforceTopmost() {
#ifdef Q_OS_WIN
    // PowerPoint 放映窗口也是 TOPMOST 且通常后创建，会把本窗口压下去；
    // 由 MainWindow 每秒调用，重新声明 TOPMOST（不移动、不改尺寸、不抢焦点）
    const auto pin = [](QWidget *w) {
        if (!w || !w->isVisible()) return;
        SetWindowPos(reinterpret_cast<HWND>(w->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    };
    pin(this);
    pin(m_leftHandle);
    pin(m_rightHandle);
    pin(m_pagerLeft);
    pin(m_pagerRight);
    // GPU 玻璃重钉：工具栏被顶回 TOPMOST 后，玻璃保持在工具栏 Z 序正下
    //（放映窗口等 TOPMOST 之上），避免层级漂移把玻璃挤到放映画面后面
    if (m_glass && m_glassActive && m_glass->isVisible())
        m_glass->reassertFollow();
#endif
}

void Toolbar::setPageInfo(int current, int total) {
    if (m_pagerLeft) m_pagerLeft->setPage(current, total);
    if (m_pagerRight) m_pagerRight->setPage(current, total);
}

void Toolbar::collapse() {
    if (!isVisible() || m_collapsed) return;
    m_collapsed = true;
    if (m_toggleAnim) m_toggleAnim->stop();   // 上一次收起/展开动画可能还在播
    m_posBeforeCollapse = pos();
    auto *slide = new QPropertyAnimation(this, "pos", this);
    slide->setDuration(260);
    slide->setEasingCurve(QEasingCurve::InCubic);
    slide->setEndValue(pos() + QPoint(0, 44));
    auto *fade = new QPropertyAnimation(this, "windowOpacity", this);
    fade->setDuration(240);
    fade->setStartValue(windowOpacity() <= 0.0 ? 1.0 : windowOpacity());
    fade->setEndValue(0.0);
    fade->setEasingCurve(QEasingCurve::InCubic);
    auto *group = new QParallelAnimationGroup(this);
    group->addAnimation(slide);
    group->addAnimation(fade);
    connect(group, &QParallelAnimationGroup::finished, this, [this] {
        // 若动画期间用户已点了展开，不要在这里把窗口藏回去
        if (m_collapsed) {
            hide();
            setWindowOpacity(1.0);
            showHandles();
        }
    });
    m_toggleAnim = group;
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void Toolbar::expand() {
    if (!m_collapsed) return;
    m_collapsed = false;
    if (m_toggleAnim) m_toggleAnim->stop();   // 收起动画没播完就展开时，先停掉旧动画
    hideHandles();
    show();
    // 两轮事件循环：布局完全生效后再定位并播放动画，
    // 避免收起/展开后 adjustSize 拿旧尺寸、指示条压错按钮的 UI 错位
    QTimer::singleShot(0, this, [this] {
        syncLayout();
        positionIndicator(false);
        QTimer::singleShot(0, this, [this] {
            syncLayout();
            positionIndicator(false);
            QPoint target = m_posBeforeCollapse;
            if (m_slideshow) target = bottomEdgePos();
            else if (m_modeChanged) { target = bottomCenterPos(); m_hasNormalPos = false; }
            m_modeChanged = false;
            move(target.x(), target.y() + 30);
            setWindowOpacity(0.0);
            auto *slide = new QPropertyAnimation(this, "pos", this);
            slide->setDuration(300);
            slide->setEasingCurve(QEasingCurve::OutCubic);
            slide->setEndValue(target);
            auto *fade = new QPropertyAnimation(this, "windowOpacity", this);
            fade->setDuration(260);
            fade->setStartValue(0.0);
            fade->setEndValue(1.0);
            fade->setEasingCurve(QEasingCurve::OutCubic);
            auto *group = new QParallelAnimationGroup(this);
            group->addAnimation(slide);
            group->addAnimation(fade);
            m_toggleAnim = group;
            group->start(QAbstractAnimation::DeleteWhenStopped);
            raise();
        });
    });
}

void Toolbar::showCollapsed() {
    // 启动即贴边：不播放动画，工具栏保持隐藏，仅在屏幕两侧显示展开箭头
    m_collapsed = true;
    m_posBeforeCollapse = pos();
    showHandles();
}

void Toolbar::showAnimated() {
    if (isVisible()) {
        raise();
        return;
    }
    show();
    const QPoint target = pos();
    move(target.x(), target.y() + 28);
    setWindowOpacity(0.0);

    auto *slide = new QPropertyAnimation(this, "pos", this);
    slide->setDuration(280);
    slide->setEndValue(target);
    slide->setEasingCurve(QEasingCurve::OutCubic);
    slide->start(QAbstractAnimation::DeleteWhenStopped);

    auto *fade = new QPropertyAnimation(this, "windowOpacity", this);
    fade->setDuration(240);
    fade->setStartValue(0.0);
    fade->setEndValue(1.0);
    fade->start(QAbstractAnimation::DeleteWhenStopped);

    // 布局完成后把指示条放到当前位置（不播放动画）
    QTimer::singleShot(0, this, [this] { positionIndicator(false); });
}

void Toolbar::resizeEvent(QResizeEvent *e) {
    QWidget::resizeEvent(e);
    positionIndicator(false);
    syncGlassContentRect();   // 面板几何变化 → 玻璃 Aligned 内容矩形同步
}

void Toolbar::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
#ifdef Q_OS_WIN
    // 关键：半透明顶层窗口创建时 Qt 已挂 WS_EX_LAYERED，但只有调用过
    // SetLayeredWindowAttributes 才能被原生命中测试；否则窗口可见却收不到
    // 鼠标（Win11 实测：命中测试直接穿透到桌面）。首个 show（未经淡入淡出
    // 动画）必须补登记；alpha 取当前透明度，不影响视觉——Qt 动画每帧会重设。
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_LAYERED) {
        BYTE a = 0;
        COLORREF c = 0;
        DWORD f = 0;
        if (!GetLayeredWindowAttributes(hwnd, &c, &a, &f) || !(f & LWA_ALPHA))
            SetLayeredWindowAttributes(hwnd, 0, BYTE(windowOpacity() * 255.0), LWA_ALPHA);
    }
#endif
    if (!m_glass)
        return;
    syncGlassContentRect();
    // 实测（Win11，2026-12-23）：在 showEvent 调用栈内嵌套 show 玻璃窗口 +
    // 就绪前同步 opacity≈0（展开淡入起点），玻璃窗口收不到首次绘制请求，
    // initializeGL 永不执行 → 2.5s 超时降级（wgr-glass.log 可复现）。
    // 修复：①启动延迟到事件循环空闲帧（脱离本 showEvent 栈）；
    //       ②就绪前不把玻璃透明度同步为 0——玻璃以 opacity 1.0 常驻，
    //         未激活前被不透明 QSS 面板完全遮住（无闪帧，设计见 enableGlass 注释），
    //         激活后由 onGlassReady / opacityChanged 联动接管透明度。
    QTimer::singleShot(0, this, [this] {
        if (!m_glass)
            return;
        m_glass->start(30);
        if (m_glassActive)
            m_glass->reassertFollow();
    });
    // GL 就绪兜底：2.5s 内未就绪（设备不支持/上下文创建失败）自动降级 QSS
    if (!m_glassActive) {
        QTimer::singleShot(2500, this, [this] {
            if (!m_glassActive && m_glass)
                fallbackToQss(QStringLiteral("GL 初始化超时（2.5s 未就绪）"));
        });
    }
}

void Toolbar::hideEvent(QHideEvent *e) {
    QWidget::hideEvent(e);
    if (m_glass)
        m_glass->stop();   // 工具栏隐藏（收起动画结束）时玻璃一并隐藏并停采样
}

// ---- GPU 液态玻璃（Phase 3）：ui/glass = auto | on | off ----

HWND Toolbar::glassNativeHwnd() const {
    return m_glass ? m_glass->nativeHwnd() : nullptr;
}

QRect Toolbar::glassContentRect() const {
    return m_panel ? m_panel->geometry() : QRect();
}

void Toolbar::setGlassMode(const QString &mode) {
    m_glassMode = mode;
    if (mode.compare(QStringLiteral("off"), Qt::CaseInsensitive) == 0) {
        // 完全使用原 QSS 外观：不创建、不保留任何玻璃资源
        if (m_glass) {
            m_glass->stop();
            m_glass->deleteLater();
            m_glass = nullptr;
        }
        if (m_glassActive) {
            m_glassActive = false;
            applyGlassPanelStyle(false);
            setSelfCaptureExcluded(this, false);
        }
        return;
    }
    enableGlass();   // auto 与 on 同路径：尝试启用，失败自动降级（on 记录原因）
}

void Toolbar::enableGlass() {
    if (m_glassActive || m_glass)
        return;   // 幂等：不重复创建采样线程与渲染资源
    m_glass = new GlassBackdropWindow;
    m_glass->setFollowMode(GlassBackdropWindow::FollowMode::Aligned);
    m_glass->setFollowTarget(reinterpret_cast<HWND>(winId()));
    connect(m_glass, &GlassBackdropWindow::glReady, this, &Toolbar::onGlassReady);
    syncGlassContentRect();
    // 工具栏自身 WDA 排除：防止玻璃采样把 QSS 像素采进背景形成叠加反馈
    setSelfCaptureExcluded(this, true);
    // 工具栏透明度（收起/展开淡入淡出）与玻璃 1:1 同步——不修改任何现有动画参数
    if (QWindow *wh = window()->windowHandle()) {
        connect(wh, &QWindow::opacityChanged, this, [this](qreal o) {
            if (m_glass && m_glassActive) m_glass->setWindowOpacity(o);
        });
    }
}

void Toolbar::onGlassReady(bool ok, const QString &info) {
    if (!m_glass)
        return;
    if (!ok) {
        fallbackToQss(QStringLiteral("GL 初始化失败: %1").arg(info));
        return;
    }
    m_glassActive = true;
    applyGlassPanelStyle(true);        // 面板底切为透明 tint，露出 GPU 玻璃
    syncGlassContentRect();
    m_glass->setWindowOpacity(windowOpacity());
    m_glass->reassertFollow();
}

void Toolbar::fallbackToQss(const QString &reason) {
    logGlassFallback(reason);
    if (m_glass) {
        m_glass->stop();
        m_glass->deleteLater();
        m_glass = nullptr;
    }
    if (m_glassActive) {
        m_glassActive = false;
        applyGlassPanelStyle(false);   // 恢复原 QSS 外观（fallback 保留）
    }
    setSelfCaptureExcluded(this, false);  // 撤销工具栏 WDA（系统截图/OBS 恢复可见）
}

void Toolbar::applyGlassPanelStyle(bool glassOn) {
    if (!m_panel) return;
    m_panel->setStyleSheet(glassOn
        ? QString(kGlassStyle) + QString(kGlassModePanelOverride)
        : QString(kGlassStyle));
}

void Toolbar::syncGlassContentRect() {
    if (m_glass)
        m_glass->setFollowContentRect(glassContentRect());
}

void Toolbar::mousePressEvent(QMouseEvent *e) {
    // 批注栏固定位置不可拖动：授课/投影场景防误拖，位置由程序统一管理
    Q_UNUSED(e)
}

void Toolbar::mouseMoveEvent(QMouseEvent *e) {
    Q_UNUSED(e)
}

void Toolbar::mouseReleaseEvent(QMouseEvent *) {
}
