import QtQuick

// WGR 生产版 QML 工具栏根：容器窗口尺寸随状态变化（QmlToolbar 按 bridge 状态 resize）
// - 普通态：底部 pill（高 56 + 阴影边距），弹层向上展开时窗口增高
// - 收起态：窗口缩为底部细条（点击展开）
// - 放映态：pill 贴容器窗口底缘，最右按钮替换为"退出放映"，上方显示页码翻页 chip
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
            popupCloseTimer.stop()
            root.shownPopup = ""
            root.popupClosing = false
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
    // pill 高 56 + 底部阴影边距 14 + 顶部余量 6 = 76；弹层高度另计
    readonly property int pillH: 76
    readonly property int popupH: root.shownPopup === "color" ? 180
                                 : root.shownPopup === "brush" ? 208
                                 : root.shownPopup === "settings" ? 432
                                 : (root.slideshow ? 124 : 204)
    width: collapsed ? 96 : (root.shownPopup === "settings" ? 656 : 640)
    height: collapsed ? 16 : (root.shownPopup === ""
                              ? (root.slideshow ? 124 : pillH)
                              : pillH + popupH)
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
            var panels = [toolbar, pageChip, colorPopup, brushPopup, menuPopup, settingsPopup]
            for (var i = 0; i < panels.length; ++i) {
                var it = panels[i]
                if (!it || !it.visible || it.width <= 0 || it.height <= 0) continue
                var p = it.mapToItem(root, 0, 0)
                list.push({ x: p.x, y: p.y, w: it.width, h: it.height,
                            r: it.radius > 0 ? it.radius : WgrTheme.rGlass, opacity: 1.0 })
            }
        }
        bridge.setGlassRegions(list)
    }

    // ---- 主题双向同步：WgrTheme.dark 为 QML 视觉唯一来源，bridge.darkMode 为宿主持久化通道 ----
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
    Connections {
        target: WgrTheme
        function onDarkChanged() {
            if (bridge.darkMode !== WgrTheme.dark) bridge.darkMode = WgrTheme.dark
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

    // ---- 弹层（锚定 pill 上方，窗口增高时可见；UI-5 统一淡入/淡出） ----
    WgrColorPicker {
        id: colorPopup
        z: 20
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.pillH + 4 }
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
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.pillH + 4 }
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
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.pillH + 4 }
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
            if (action === "退出 WGR") { root.closeAll(); bridge.quitRequested() }
            else if (action === "退出放映") { root.closeAll(); bridge.exitShowRequested() }
            else if (action === "开机自启") bridge.autostartToggleRequested()
            else if (action === "切换主题") WgrTheme.toggleTheme()
            else if (action === "设置") bridge.openPopup("settings")
            else root.closeAll()
        }
    }

    // ---- 设置中心弹层（菜单"设置"进入，6 页卡片） ----
    WgrSettings {
        id: settingsPopup
        z: 20
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.pillH + 4 }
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
        buildLabel: "UI-5"
        buildChip: "UI-5 候选"
    }

    // ---- 放映页码翻页 chip（pill 上方居中，仅放映模式且无弹层时显示） ----
    WgrGlassPanel {
        id: pageChip
        z: 20
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.pillH + 4 }
        visible: root.slideshow && root.shownPopup === "" && !root.collapsed
        width: 204; height: 36; radius: WgrTheme.rBar
        backdropSource: null
        liveBackdrop: bridge.liveBackdrop
        shadowEnabled: true

        Row {
            anchors.centerIn: parent
            spacing: WgrTheme.lg

            Text {
                id: prevPage
                text: "◀"
                font { family: WgrTheme.fontFamily; pixelSize: 13 }
                color: prevHit.containsMouse ? WgrTheme.t.accentInk : WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
                Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                MouseArea {
                    id: prevHit
                    anchors.fill: parent; anchors.margins: -8
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bridge.pageFlipRequested(-1)
                }
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 78; height: 24; radius: WgrTheme.rPill
                color: WgrTheme.t.surfaceInset
                border.width: 1
                border.color: WgrTheme.t.groupBorder
                Text {
                    anchors.centerIn: parent
                    text: bridge.pageTotal > 0 ? (bridge.pageCurrent + " / " + bridge.pageTotal) : "—"
                    font { family: WgrTheme.monoFamily; pixelSize: 13; weight: Font.DemiBold }
                    color: WgrTheme.t.text
                }
            }
            Text {
                id: nextPage
                text: "▶"
                font { family: WgrTheme.fontFamily; pixelSize: 13 }
                color: nextHit.containsMouse ? WgrTheme.t.accentInk : WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
                Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                MouseArea {
                    id: nextHit
                    anchors.fill: parent; anchors.margins: -8
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bridge.pageFlipRequested(1)
                }
            }
        }
    }

    // ---- 工具栏 pill（底部居中） ----
    WgrToolbar {
        id: toolbar
        z: 10
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 10 }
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
    readonly property var glassSig: [
        bridge.liveBackdrop,
        root.width, root.height, root.popup, root.collapsed, root.slideshow, root.toolbarWidth,
        toolbar.visible, toolbar.x, toolbar.y, toolbar.width, toolbar.height, toolbar.radius,
        pageChip.visible, pageChip.x, pageChip.y, pageChip.width, pageChip.height, pageChip.radius,
        colorPopup.visible, colorPopup.x, colorPopup.y, colorPopup.width, colorPopup.height, colorPopup.radius,
        brushPopup.visible, brushPopup.x, brushPopup.y, brushPopup.width, brushPopup.height, brushPopup.radius,
        menuPopup.visible, menuPopup.x, menuPopup.y, menuPopup.width, menuPopup.height, menuPopup.radius,
        settingsPopup.visible, settingsPopup.x, settingsPopup.y, settingsPopup.width, settingsPopup.height, settingsPopup.radius
    ]
    onGlassSigChanged: Qt.callLater(root.reportGlassRegions)
}
