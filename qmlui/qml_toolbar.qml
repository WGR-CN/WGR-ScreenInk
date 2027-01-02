import QtQuick

// LumaInk 生产版 QML 工具栏根（原 WGR）：容器窗口尺寸随状态变化（QmlToolbar 按 bridge 状态 resize）
// - 普通态：底部 pill（高 56 + 阴影边距），弹层向上展开时窗口增高
// - 收起态：窗口缩为底部细条（点击展开）
// - 放映态：pill 贴容器窗口底缘，最右按钮替换为"退出放映"；翻页条由宿主绘制在屏幕左右两侧
Item {
    id: root

    readonly property bool collapsed: bridge.collapsed
    readonly property string popup: bridge.popupOpen        // "" | "color" | "brush" | "menu" | "settings"
    readonly property bool slideshow: bridge.slideshow
    // UI-5: panel transition state. `shownPopup` stays on the exiting panel for
    // durExit so the fade-out is not clipped by an immediate window resize.
    property string shownPopup: ""
    property bool popupClosing: false
    readonly property bool popupOpening: root.popup !== "" && !root.popupClosing

    onPopupChanged: {
        if (root.popup !== "") {
            popupCloseTimer.stop()
            root.popupClosing = false
            root.shownPopup = root.popup
        } else if (root.shownPopup !== "") {
            root.popupClosing = true
            popupCloseTimer.restart()
        }
    }
    onCollapsedChanged: {
        if (root.collapsed) {
            // 收起时跳过高度过渡，直接落位（收起高度不在 popupHAnim 分支内，
            // 此处保证 popupHAnim 立即归零，避免再次展开时出现陈旧高度）
            root.heightSnap = true
            popupCloseTimer.stop()
            root.shownPopup = ""
            root.popupClosing = false
        } else {
            root.heightSnap = false
        }
    }
    Timer {
        id: popupCloseTimer
        interval: WgrTheme.durExit
        repeat: false
        onTriggered: {
            if (root.popup === "") {
                root.shownPopup = ""
                root.popupClosing = false
            }
        }
    }

    // 容器窗口目标尺寸（QmlToolbar C++ 端读取并 resize 窗口）
    // pill 高 56 + 底部阴影边距 10 + 顶部余量 10 = 76；弹层高度另计。
    // 放映模式贴屏幕最下沿时去掉底部 10px 透明阴影留白（窗口缩为 66 高），
    // 这样 pill 视觉底缘仍贴屏幕底边，同时整个窗口不越出屏幕，GPU 背景采样矩形合法。
    readonly property int pillH: 76
    readonly property bool edgeDocked: root.slideshow
    readonly property int bottomGap: root.edgeDocked ? 0 : 10
    readonly property int baseH: pillH - (root.edgeDocked ? 10 : 0)
    // 弹层目标高度（按当前 shownPopup 决定；"" 时为 0，关闭也走平滑收拢）
    readonly property int popupHInstant: root.shownPopup === "color" ? 180
                                        : root.shownPopup === "brush" ? 208
                                        : root.shownPopup === "settings" ? 432
                                        : root.shownPopup === "menu" ? 164
                                        : 0
    // 闪屏修复：弹层高度平滑过渡。此前容器窗口高度在弹层开合时一帧跳变：
    // 底部锚定的 pill 重绘滞后一帧会产生可见错位，GPU 玻璃窗口瞬时 resize
    // （QOpenGLWidget FBO 重建）再落后一帧，表现为"点按钮闪屏而非缓入缓出"。
    // 高度按 durPanel 逐帧过渡后，窗口与玻璃窗口跟随动画同步缩放。
    // collapsed 切换时由 onCollapsedChanged 置 heightSnap 跳过过渡直接落位。
    property bool heightSnap: false
    property int popupHAnim: root.popupHInstant
    Behavior on popupHAnim {
        enabled: !root.heightSnap
        NumberAnimation {
            duration: WgrTheme.durPanel
            easing.type: Easing.OutCubic
        }
    }
    width: collapsed ? 96 : (root.shownPopup === "settings" ? 656 : 640)
    height: collapsed ? 16 : root.baseH + root.popupHAnim
    // 放映态 pill 更宽，容纳 "退出放映" 按钮而不溢出
    readonly property int toolbarWidth: root.slideshow ? 592 : 544

    function closeAll() { bridge.closePopup() }
    function togglePopup(name) {
        if (root.popup === name) {
            root.closeAll()
            return
        }
        root.closeAll()
        bridge.openPopup(name)
    }

    // UI-4：向宿主上报当前可见玻璃面板的矩形（相对 root 逻辑坐标），
    // 宿主用它们驱动 GlassBackdropWindow 的多区域 GPU 合成。
    function reportGlassRegions() {
        if (!bridge || !bridge.setGlassRegions) return
        var list = []
        if (!root.collapsed) {
            var panels = [toolbar, colorPopup, brushPopup, menuPopup, settingsPopup]
            for (var i = 0; i < panels.length; ++i) {
                var it = panels[i]
                if (!it || !it.visible || it.width <= 0 || it.height <= 0) continue
                var p = it.mapToItem(root, 0, 0)
                // 透明度逐帧随面板动画上报（开/关淡入淡出期间玻璃区域同步淡入淡出，
                // 修复关闭弹层时玻璃底板不随内容淡出、瞬间跳变消失的闪屏）
                list.push({ x: p.x, y: p.y, w: it.width, h: it.height,
                            r: it.radius > 0 ? it.radius : WgrTheme.rGlass, opacity: it.opacity })
            }
        }
        bridge.setGlassRegions(list)
    }

    // ---- 主题同步：bridge.darkMode 是唯一来源；用户切换走 bridge.requestTheme() → 宿主落盘/回写 ----
    Component.onCompleted: {
        WgrTheme.dark = bridge.darkMode
        if (bridge.popupOpen !== "") root.shownPopup = bridge.popupOpen
        Qt.callLater(root.reportGlassRegions)
    }
    Connections {
        target: bridge
        function onDarkModeChanged() {
            if (WgrTheme.dark !== bridge.darkMode) WgrTheme.dark = bridge.darkMode
        }
    }

    // ---- 收起态：贴边细条（点击任意处展开） ----
    Rectangle {
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom }
        width: 72; height: 8; radius: 4
        gradient: Gradient {
            GradientStop { position: 0.0; color: WgrTheme.dark ? Qt.rgba(1, 1, 1, 0.42) : Qt.rgba(1, 1, 1, 0.90) }
            GradientStop { position: 1.0; color: WgrTheme.dark ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.22) }
        }
        border.width: 1
        border.color: WgrTheme.dark ? Qt.rgba(1, 1, 1, 0.22) : Qt.rgba(0, 0, 0, 0.12)
        visible: root.collapsed
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: bridge.expandRequested() }
    }

    // ---- 点击弹层外部关闭（问题 2）----
    // 说明：工具栏窗口外（桌面/其它应用）的点击由宿主 QmlToolbar 的 WH_MOUSE_LL 钩子处理；
    // 本应用其它窗口（批注层/翻页条/贴边箭头）的点击由宿主 qApp 事件过滤器处理；
    // 窗口内但落在 pill / 弹层透明边距上的点击同样由宿主按面板矩形判定。
    // 这里不再放 QML 全窗 TapHandler：Qt 的 TapHandler 不会彼此独占，会与弹层/菜单项
    // 自身的 TapHandler 同时触发，导致点菜单项时又立刻关闭弹层。

    // ---- 弹层（锚定 pill 上方，窗口增高时可见；UI-5 统一淡入/淡出） ----
    WgrColorPicker {
        id: colorPopup
        z: 20
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.baseH + 4 }
        visible: root.shownPopup === "color" && !root.collapsed
        opacity: root.popup === "color" && root.popupOpening ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: root.popupOpening ? WgrTheme.durPanel : WgrTheme.durExit
                easing.type: root.popupOpening ? Easing.OutCubic : Easing.InCubic
            }
        }
        liveBackdrop: bridge.liveBackdrop
        currentColor: bridge.currentColor
        showOpacity: false            // 生产 Overlay 无墨迹透明度属性，该行隐藏
        onColorPicked: (c) => bridge.colorPicked(c)
    }

    WgrBrushPanel {
        id: brushPopup
        z: 20
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.baseH + 4 }
        visible: root.shownPopup === "brush" && !root.collapsed
        opacity: root.popup === "brush" && root.popupOpening ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: root.popupOpening ? WgrTheme.durPanel : WgrTheme.durExit
                easing.type: root.popupOpening ? Easing.OutCubic : Easing.InCubic
            }
        }
        liveBackdrop: bridge.liveBackdrop
        brushWidth: bridge.brushWidth
        brushColor: bridge.currentColor
        brushMode: bridge.qmlTool     // 0 pen 1 highlighter 2 arrow(cursor) 3 eraser -> 面板按 0/1/2 高亮
        onModeSelected: (m) => bridge.qmlTool = m === 1 ? 1 : (m === 2 ? 2 : 0)
        onWidthEdited: (w) => bridge.brushWidth = w
    }

    WgrMenu {
        id: menuPopup
        z: 20
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.baseH + 4 }
        visible: root.shownPopup === "menu" && !root.collapsed
        opacity: root.popup === "menu" && root.popupOpening ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: root.popupOpening ? WgrTheme.durPanel : WgrTheme.durExit
                easing.type: root.popupOpening ? Easing.OutCubic : Easing.InCubic
            }
        }
        liveBackdrop: bridge.liveBackdrop
        onItemClicked: (action) => {
            // “...”菜单在普通/放映模式保持相同项，且不提供退出程序/退出放映；
            // 退出放映只保留底部专用按钮，退出 LumaInk 只保留托盘右键菜单。
            if (action === "开机自启") bridge.autostartToggleRequested()
            else if (action === "切换主题") bridge.requestTheme(!WgrTheme.dark)
            else if (action === "设置") bridge.openPopup("settings")
            else root.closeAll()
        }
    }

    // ---- 设置中心弹层（菜单"设置"进入，6 页卡片） ----
    WgrSettings {
        id: settingsPopup
        z: 20
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.baseH + 4 }
        visible: root.shownPopup === "settings" && !root.collapsed
        opacity: root.popup === "settings" && root.popupOpening ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: root.popupOpening ? WgrTheme.durPanel : WgrTheme.durExit
                easing.type: root.popupOpening ? Easing.OutCubic : Easing.InCubic
            }
        }
        backdropSource: null           // 与工具栏一致：生产无 QML 内部背景源，玻璃自动降级
        liveBackdrop: bridge.liveBackdrop
        liveGlass: bridge.liveBackdrop
        versionText: bridge.appVersion
    }

    // ---- 工具栏 pill（底部居中） ----
    WgrToolbar {
        id: toolbar
        z: 10
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.bottomGap }
        visible: !root.collapsed
        width: root.toolbarWidth
        backdropSource: null            // 生产：无 QML 内部背景源，玻璃面板自动降级
        liveBackdrop: bridge.liveBackdrop
        currentTool: bridge.qmlTool
        canUndo: bridge.canUndo
        canRedo: bridge.canRedo
        slideshow: root.slideshow
        openPopup: root.popup

        onToolRequested: (t) => { bridge.qmlTool = t }
        onUndoRequested: bridge.undoRequested()
        onRedoRequested: bridge.redoRequested()
        onClearRequested: bridge.clearRequested()
        onColorRequested: root.togglePopup("color")
        onBrushRequested: root.togglePopup("brush")
        onMenuRequested: root.togglePopup("menu")
        onCollapseRequested: bridge.collapseRequested()
        onExitShowRequested: { root.closeAll(); bridge.exitShowRequested() }
    }

    // UI-4：读取所有会影响面板矩形/可见性的属性，任一变化即上报宿主
    // 弹层 opacity 也纳入依赖：淡入/淡出动画期间玻璃区域透明度逐帧同步
    readonly property var glassSig: [
        bridge.liveBackdrop,
        root.width, root.height, root.popup, root.collapsed, root.slideshow, root.toolbarWidth,
        toolbar.visible, toolbar.x, toolbar.y, toolbar.width, toolbar.height, toolbar.radius,
        colorPopup.visible, colorPopup.x, colorPopup.y, colorPopup.width, colorPopup.height, colorPopup.radius, colorPopup.opacity,
        brushPopup.visible, brushPopup.x, brushPopup.y, brushPopup.width, brushPopup.height, brushPopup.radius, brushPopup.opacity,
        menuPopup.visible, menuPopup.x, menuPopup.y, menuPopup.width, menuPopup.height, menuPopup.radius, menuPopup.opacity,
        settingsPopup.visible, settingsPopup.x, settingsPopup.y, settingsPopup.width, settingsPopup.height, settingsPopup.radius, settingsPopup.opacity
    ]
    onGlassSigChanged: Qt.callLater(root.reportGlassRegions)
}
