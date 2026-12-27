#pragma once
// WGR - Writing Glass Realtime | GPL-3.0-or-later
// M3 生产集成：QML 工具栏与宿主(QmlToolbar 容器)之间的数据桥。
// 桥只做状态镜像与信号转发，不持有任何核心对象指针；
// QML 层永远不直接触碰 Overlay / Stroke / 渲染缓存。
#include <QColor>
#include <QObject>
#include <QString>
#include <QVariantList>

class WgrBridge : public QObject {
    Q_OBJECT
    // QML 语义工具编号（与原型一致）：0 画笔 1 荧光笔 2 箭头(鼠标) 3 橡皮
    Q_PROPERTY(int qmlTool READ qmlTool WRITE setQmlTool NOTIFY qmlToolChanged)
    Q_PROPERTY(QColor currentColor READ currentColor WRITE setCurrentColor NOTIFY currentColorChanged)
    Q_PROPERTY(qreal brushWidth READ brushWidth WRITE setBrushWidth NOTIFY brushWidthChanged)
    Q_PROPERTY(bool canUndo READ canUndo WRITE setCanUndo NOTIFY canUndoChanged)
    Q_PROPERTY(bool canRedo READ canRedo WRITE setCanRedo NOTIFY canRedoChanged)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)
    Q_PROPERTY(bool followSystemTheme READ followSystemTheme NOTIFY followSystemThemeChanged)
    Q_PROPERTY(bool slideshow READ slideshow WRITE setSlideshow NOTIFY slideshowChanged)
    Q_PROPERTY(int pageCurrent READ pageCurrent WRITE setPageCurrent NOTIFY pageInfoChanged)
    Q_PROPERTY(int pageTotal READ pageTotal WRITE setPageTotal NOTIFY pageInfoChanged)
    Q_PROPERTY(bool collapsed READ collapsed WRITE setCollapsed NOTIFY collapsedChanged)
    Q_PROPERTY(bool autostart READ autostart WRITE setAutostart NOTIFY autostartChanged)
    Q_PROPERTY(QString popupOpen READ popupOpen NOTIFY popupChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    // UI-4：真实 GPU 玻璃是否已接管（仅当 GL 就绪、采样有效且宿主安全激活后为 true）
    Q_PROPERTY(bool liveBackdrop READ liveBackdrop NOTIFY liveBackdropChanged)
    Q_PROPERTY(QString glassBackend READ glassBackend NOTIFY glassBackendChanged)
    // Settings-2：设置中心状态镜像（宿主写入，QML 读取；QML 修改走 request* 信号由宿主落盘/应用）
    Q_PROPERTY(QString glassMode READ glassMode NOTIFY glassModeChanged)
    Q_PROPERTY(bool startupCollapsed READ startupCollapsed NOTIFY startupCollapsedChanged)
    Q_PROPERTY(bool slideshowAuto READ slideshowAuto NOTIFY slideshowAutoChanged)
    Q_PROPERTY(int defaultTool READ defaultTool NOTIFY defaultToolChanged)
    Q_PROPERTY(QString settingsPath READ settingsPath NOTIFY settingsPathChanged)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    // UI-5 发行版：关于页自动检查更新
    Q_PROPERTY(bool autoCheckUpdate READ autoCheckUpdate NOTIFY autoCheckUpdateChanged)
    Q_PROPERTY(QString updateStatus READ updateStatus NOTIFY updateStatusChanged)

public:
    explicit WgrBridge(QObject *parent = nullptr);

    int qmlTool() const { return m_qmlTool; }
    void setQmlTool(int t);
    QColor currentColor() const { return m_currentColor; }
    void setCurrentColor(const QColor &c);
    qreal brushWidth() const { return m_brushWidth; }
    void setBrushWidth(qreal w);
    bool canUndo() const { return m_canUndo; }
    void setCanUndo(bool v);
    bool canRedo() const { return m_canRedo; }
    void setCanRedo(bool v);
    bool darkMode() const { return m_darkMode; }
    void setDarkMode(bool v);
    bool followSystemTheme() const { return m_followSystemTheme; }
    void setFollowSystemTheme(bool v);
    bool slideshow() const { return m_slideshow; }
    void setSlideshow(bool v);
    int pageCurrent() const { return m_pageCurrent; }
    void setPageCurrent(int v);
    int pageTotal() const { return m_pageTotal; }
    void setPageTotal(int v);
    bool collapsed() const { return m_collapsed; }
    void setCollapsed(bool v);
    bool autostart() const { return m_autostart; }
    void setAutostart(bool v);
    QString popupOpen() const { return m_popup; }
    QString appVersion() const { return QStringLiteral("v1.3"); }
    bool liveBackdrop() const { return m_liveBackdrop; }
    void setLiveBackdrop(bool v);
    QString glassBackend() const { return m_glassBackend; }
    void setGlassBackend(const QString &backend);

    // ---- Settings-2 状态镜像 ----
    QString glassMode() const { return m_glassMode; }
    void setGlassMode(const QString &mode);
    bool startupCollapsed() const { return m_startupCollapsed; }
    void setStartupCollapsed(bool v);
    bool slideshowAuto() const { return m_slideshowAuto; }
    void setSlideshowAuto(bool v);
    int defaultTool() const { return m_defaultTool; }
    void setDefaultTool(int tool);
    QString settingsPath() const { return m_settingsPath; }
    void setSettingsPath(const QString &path);
    QString qtVersion() const;
    bool autoCheckUpdate() const { return m_autoCheckUpdate; }
    void setAutoCheckUpdate(bool v);
    QString updateStatus() const { return m_updateStatus; }
    void setUpdateStatus(const QString &s);

    // 宿主驱动的整体状态推送（QmlToolbar 各 setter 内部调用，同值短路防回环）
    void pushPopup(const QString &name);

signals:
    // ---- QML -> 宿主（QmlToolbar 连接并映射为 Toolbar 兼容信号） ----
    void colorPicked(const QColor &c);
    void undoRequested();
    void redoRequested();
    void clearRequested();
    void collapseRequested();
    void expandRequested();
    void quitRequested();
    void exitShowRequested();
    void pageFlipRequested(int delta);
    void autostartToggleRequested();
    // LumaInk v1.3：主题切换与跟随系统均由用户显式请求，宿主落盘并回写桥
    void themeRequested(bool dark);
    void followSystemThemeRequested(bool enabled);
    void glassRegionsUpdated(const QVariantList &regions);
    // Settings-2：QML 只发出请求，宿主负责校验、落盘并回写状态（避免虚假控件）
    void glassModeRequested(const QString &mode);
    void startupCollapsedRequested(bool collapsed);
    void slideshowAutoRequested(bool enabled);
    void defaultToolRequested(int tool);
    void penColorRequested(const QColor &c);
    void penWidthRequested(qreal w);
    void resetPenDefaultsRequested();
    void resetSettingsRequested();
    void autoCheckUpdateRequested(bool enabled);
    void checkUpdateRequested();
    // ---- 状态变化（宿主与 QML 双向感知） ----
    void qmlToolChanged(int t);
    void currentColorChanged(const QColor &c);
    void brushWidthChanged(qreal w);
    void canUndoChanged(bool v);
    void canRedoChanged(bool v);
    void darkModeChanged(bool v);
    void followSystemThemeChanged(bool v);
    void slideshowChanged(bool v);
    void pageInfoChanged();
    void collapsedChanged(bool v);
    void autostartChanged(bool v);
    void popupChanged();
    void liveBackdropChanged(bool v);
    void glassBackendChanged(const QString &backend);
    void glassModeChanged(const QString &mode);
    void startupCollapsedChanged(bool v);
    void slideshowAutoChanged(bool v);
    void defaultToolChanged(int tool);
    void settingsPathChanged(const QString &path);
    void autoCheckUpdateChanged(bool v);
    void updateStatusChanged(const QString &s);

public slots:
    void openPopup(const QString &name) { pushPopup(name); }
    void closePopup() { pushPopup(QString()); }
    // QML -> 宿主：上报当前可见玻璃面板矩形（root 逻辑坐标：x/y/w/h/r/opacity）
    Q_INVOKABLE void setGlassRegions(const QVariantList &regions) {
        emit glassRegionsUpdated(regions);
    }
    Q_INVOKABLE void requestGlassMode(const QString &mode) { emit glassModeRequested(mode); }
    Q_INVOKABLE void requestStartupCollapsed(bool collapsed) { emit startupCollapsedRequested(collapsed); }
    Q_INVOKABLE void requestSlideshowAuto(bool enabled) { emit slideshowAutoRequested(enabled); }
    Q_INVOKABLE void requestDefaultTool(int tool) { emit defaultToolRequested(tool); }
    Q_INVOKABLE void requestPenColor(const QColor &c) { emit penColorRequested(c); }
    Q_INVOKABLE void requestPenWidth(qreal w) { emit penWidthRequested(w); }
    Q_INVOKABLE void requestResetPenDefaults() { emit resetPenDefaultsRequested(); }
    Q_INVOKABLE void requestResetSettings() { emit resetSettingsRequested(); }
    Q_INVOKABLE void requestAutoCheckUpdate(bool enabled) { emit autoCheckUpdateRequested(enabled); }
    Q_INVOKABLE void requestCheckUpdate() { emit checkUpdateRequested(); }
    Q_INVOKABLE void requestTheme(bool dark) { emit themeRequested(dark); }
    Q_INVOKABLE void requestFollowSystemTheme(bool enabled) { emit followSystemThemeRequested(enabled); }

private:
    int m_qmlTool = 2;            // 默认鼠标/箭头模式（QML 语义 0 画笔 / 1 荧光笔 / 2 鼠标 / 3 橡皮）
    QColor m_currentColor = QColor("#FF3B30");
    qreal m_brushWidth = 4.0;
    bool m_canUndo = false;
    bool m_canRedo = false;
    bool m_darkMode = true;
    bool m_followSystemTheme = true;
    bool m_slideshow = false;
    int m_pageCurrent = 0;
    int m_pageTotal = 0;
    bool m_collapsed = false;
    bool m_autostart = false;
    QString m_popup;              // "" | "color" | "brush" | "menu" | "settings"
    bool m_liveBackdrop = false;
    QString m_glassBackend = QStringLiteral("pseudo-idle");
    QString m_glassMode = QStringLiteral("auto");
    bool m_startupCollapsed = true;
    bool m_slideshowAuto = true;
    int m_defaultTool = 1;       // C++ Tool 枚举：1 画笔 / 2 荧光笔 / 3 橡皮
    QString m_settingsPath;
    bool m_autoCheckUpdate = true;
    QString m_updateStatus;
};