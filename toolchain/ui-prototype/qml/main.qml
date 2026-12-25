import QtQuick

// Phase 6 prototype main scene: demo slide backdrop + glass toolbar +
// popovers + theme toggle + C++ bridge readout. Standalone only.
Item {
    id: scene

    width: 980
    height: 640

    // ---- demo backdrop (simulated slide / desktop content) ----
    Rectangle {
        id: demoSlideBody
        z: 0
        anchors.fill: parent
        radius: 24

        gradient: Gradient {
            GradientStop { position: 0; color: WgrTheme.dark ? "#23282E" : "#EAF1F5" }
            GradientStop { position: 1; color: WgrTheme.dark ? "#171B20" : "#D8E5EC" }
        }

        // bright decorative blobs -> make the glass blur legible
        Rectangle { x: 60;  y: 90;  width: 180; height: 180; radius: 90; color: "#FF8A5C"; opacity: 0.85 }
        Rectangle { x: 760; y: 60;  width: 150; height: 150; radius: 75; color: "#3EC8FF"; opacity: 0.8 }
        Rectangle { x: 700; y: 460; width: 220; height: 140; radius: 20; color: "#B9FF5C"; opacity: 0.8 }
        Rectangle { x: 90;  y: 430; width: 150; height: 150; radius: 75; color: "#C86BFF"; opacity: 0.75 }

        Text {
            x: 70; y: 300
            text: "模拟幻灯片标题 — Lecture Slide"
            font { family: WgrTheme.fontFamily; pixelSize: 34; weight: Font.DemiBold }
            color: WgrTheme.dark ? "#DDE6EE" : "#22303C"
        }
        Text {
            x: 70; y: 352
            text: "背景内容在玻璃面板下方被真实模糊 — backdrop genuinely blurred"
            font { family: WgrTheme.fontFamily; pixelSize: 14 }
            color: WgrTheme.t.textDim
        }
    }

    // ---- theme toggle chip ----
    Rectangle {
        id: themeChip
        z: 10
        x: parent.width - 132
        y: 16
        width: 116; height: 36; radius: WgrTheme.rPill
        color: WgrTheme.t.surface
        border.color: WgrTheme.t.stroke

        Row {
            anchors.centerIn: parent
            spacing: WgrTheme.sm
            WgrIcon { name: "theme"; color: WgrTheme.t.accent; width: 20; height: 20 }
            Text {
                text: WgrTheme.dark ? "深色主题" : "浅色主题"
                font { family: WgrTheme.fontFamily; pixelSize: 12 }
                color: WgrTheme.t.text
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: { WgrTheme.toggleTheme(); bridge.darkMode = WgrTheme.dark } }
    }

    // ---- floating glass toolbar (bottom center, pill) ----
    WgrToolbar {
        id: toolbar
        z: 10
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 28
        width: 560
        backdropSource: demoSlideBody
        currentTool: bridge.tool
        canUndo: bridge.canUndo
        canRedo: bridge.canRedo

        onToolRequested: (t) => { bridge.tool = t }
        onUndoRequested: bridge.undo()
        onRedoRequested: bridge.redo()
        onClearRequested: bridge.clearInk()
        onColorRequested: { closeAll(); colorPopup.visible = true; colorPopup.openT = 0 }
        onBrushRequested: { closeAll(); brushPopup.visible = true; brushPopup.openT = 0 }
        onMenuRequested: { closeAll(); menuPopup.visible = true; menuPopup.openT = 0 }
    }

    function closeAll() {
        colorPopup.visible = false
        brushPopup.visible = false
        menuPopup.visible = false
        settingsPopup.visible = false
    }

    // ---- popovers ----
    WgrColorPicker {
        id: colorPopup
        z: 20
        x: (parent.width - width) / 2
        y: parent.height - 300
        visible: false
        backdropSource: demoSlideBody
        currentColor: bridge.currentColor
        inkOpacity: bridge.inkOpacity
        onColorPicked: (c) => { bridge.currentColor = c }
    }

    WgrBrushPanel {
        id: brushPopup
        z: 20
        x: (parent.width - width) / 2
        y: parent.height - 340
        visible: false
        backdropSource: demoSlideBody
        brushWidth: bridge.brushWidth
        brushColor: bridge.currentColor
        brushMode: bridge.tool === 1 ? 1 : (bridge.tool === 2 ? 2 : 0)
        onModeSelected: (m) => { bridge.tool = m === 1 ? 1 : (m === 2 ? 2 : 0) }
        onBrushWidthChanged: bridge.brushWidth = brushWidth
    }

    WgrMenu {
        id: menuPopup
        z: 20
        x: (parent.width - width) / 2
        y: parent.height - 360
        visible: false
        backdropSource: demoSlideBody
        onItemClicked: (action) => {
            if (action === "设置中心") { closeAll(); settingsPopup.visible = true; settingsPopup.openT = 0 }
            else if (action === "退出 WGR") Qt.quit()
            menuPopup.visible = false
        }
    }

    WgrSettings {
        id: settingsPopup
        z: 20
        x: (parent.width - width) / 2
        y: parent.height - 456
        visible: false
        backdropSource: demoSlideBody
        versionText: bridge.appVersion
        buildLabel: "Phase 6 UI Prototype · commit " + bridge.commitId
    }

    Component.onCompleted: {
        WgrTheme.dark = bridge.darkMode
        if (bridge.startScene === "color") { closeAll(); colorPopup.visible = true }
        else if (bridge.startScene === "brush") { closeAll(); brushPopup.visible = true }
        else if (bridge.startScene === "menu") { closeAll(); menuPopup.visible = true }
        else if (bridge.startScene === "settings") { closeAll(); settingsPopup.visible = true }
    }

    // ---- C++ -> QML push demo: page-flip counter fed by the bridge timer ----
    Rectangle {
        z: 10
        x: 24; y: 16
        width: pageChipText.width + 24
        height: 36; radius: WgrTheme.rPill
        color: WgrTheme.t.surface
        border.color: WgrTheme.t.stroke
        Text {
            id: pageChipText
            anchors.centerIn: parent
            text: "C++ 推送 · 第 " + bridge.pageNumber + " 页 · " + bridge.engineInfo
            font { family: WgrTheme.fontFamily; pixelSize: 12 }
            color: WgrTheme.t.textDim
        }
    }
}
