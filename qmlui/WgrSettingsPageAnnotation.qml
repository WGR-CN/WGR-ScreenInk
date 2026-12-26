import QtQuick

// Settings-2 批注：默认工具 / 默认颜色 / 默认线宽（真实控件，修改即持久化并作用于 Overlay）
// 笔刷行为为只读事实说明；恢复默认笔触是真实操作。
Item {
    id: page

    property bool syncingWidth: false

    function currentSwatchName() {
        return String(bridge.currentColor).toLowerCase()
    }
    function syncWidthFromBridge() {
        if (page.syncingWidth) return
        const w = bridge.brushWidth
        if (Math.abs(penWidthSlider.value - w) > 0.005) {
            page.syncingWidth = true
            penWidthSlider.value = w
            page.syncingWidth = false
        }
    }

    width: parent ? parent.width : 420
    height: col.height

    Component.onCompleted: syncWidthFromBridge()

    Connections {
        target: bridge
        function onBrushWidthChanged() { page.syncWidthFromBridge() }
    }

    Column {
        id: col
        width: parent.width
        spacing: WgrTheme.md

        Rectangle {
            width: parent.width
            height: c1.height + WgrTheme.xl
            radius: WgrTheme.rPanel
            color: WgrTheme.t.settingsCard
            border.width: 1
            border.color: WgrTheme.t.glassOutline

            Rectangle {
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
                height: 1
                radius: 1
                color: WgrTheme.t.glassRimTop
                opacity: WgrTheme.dark ? 0.30 : 0.75
            }

            Column {
                id: c1
                x: WgrTheme.md
                y: WgrTheme.md
                width: parent.width - WgrTheme.md * 2
                spacing: 2

                Row {
                    height: 22
                    spacing: 6
                    Rectangle {
                        width: 3; height: 12; radius: 1.5
                        anchors.verticalCenter: parent.verticalCenter
                        color: WgrTheme.t.accent
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "默认工具"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                WgrSettingRow {
                    objectName: "rowDefaultTool"
                    title: "批注工具"
                    description: "切换批注时优先使用，重启后保持"
                    control: WgrChoice {
                        objectName: "choiceDefaultTool"
                        options: ["画笔", "荧光笔", "橡皮"]
                        currentIndex: bridge.defaultTool === 2 ? 1
                                     : (bridge.defaultTool === 3 ? 2 : 0)
                        onChosen: (index) => bridge.requestDefaultTool(
                            index === 0 ? 1 : (index === 1 ? 2 : 3))
                    }
                }
            }
        }

        Rectangle {
            width: parent.width
            height: c2.height + WgrTheme.xl
            radius: WgrTheme.rPanel
            color: WgrTheme.t.settingsCard
            border.width: 1
            border.color: WgrTheme.t.glassOutline

            Rectangle {
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
                height: 1
                radius: 1
                color: WgrTheme.t.glassRimTop
                opacity: WgrTheme.dark ? 0.30 : 0.75
            }

            Column {
                id: c2
                x: WgrTheme.md
                y: WgrTheme.md
                width: parent.width - WgrTheme.md * 2
                spacing: WgrTheme.sm

                Row {
                    height: 22
                    spacing: 6
                    Rectangle {
                        width: 3; height: 12; radius: 1.5
                        anchors.verticalCenter: parent.verticalCenter
                        color: WgrTheme.t.accent
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "默认颜色与线宽"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                Row {
                    width: parent.width
                    height: 34
                    spacing: WgrTheme.sm

                    Text {
                        text: "默认颜色"
                        font { family: WgrTheme.fontFamily; pixelSize: 12 }
                        color: WgrTheme.t.textDim
                        anchors.verticalCenter: parent.verticalCenter
                        width: 56
                    }

                    Row {
                        spacing: WgrTheme.sm
                        anchors.verticalCenter: parent.verticalCenter
                        Repeater {
                            model: WgrTheme.inkColors

                            Item {
                                id: swatch
                                readonly property bool selected: page.currentSwatchName()
                                    === String(modelData).toLowerCase()
                                objectName: "penSwatch" + String(modelData).replace("#", "")
                                property string swatchColor: String(modelData)
                                width: 32
                                height: 32
                                scale: press.pressed ? 0.93 : (hover.hovered ? 1.08 : (selected ? 1.03 : 1.0))
                                Behavior on scale {
                                    NumberAnimation {
                                        duration: press.pressed ? WgrTheme.durPress : WgrTheme.durHover
                                        easing.type: Easing.OutCubic
                                    }
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 16
                                    color: swatch.swatchColor
                                    border.width: 1
                                    border.color: swatch.selected ? WgrTheme.t.accent
                                                                 : Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.22 : 0.55)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 16
                                        gradient: Gradient {
                                            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.30 : 0.42) }
                                            GradientStop { position: 0.55; color: Qt.rgba(1, 1, 1, 0.0) }
                                        }
                                    }
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: -3
                                    radius: WgrTheme.rPill
                                    color: "transparent"
                                    border.width: 2
                                    border.color: WgrTheme.t.accent
                                    opacity: swatch.selected ? 1 : 0
                                    Behavior on opacity { NumberAnimation { duration: WgrTheme.durIndicator } }
                                }

                                WgrIcon {
                                    anchors.centerIn: parent
                                    name: "check"
                                    width: 16; height: 16
                                    color: (swatch.swatchColor === "#FF9F0A" || swatch.swatchColor === "#30D158")
                                           ? "#1A1D21" : "#FFFFFF"
                                    opacity: swatch.selected ? 1 : 0
                                }

                                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                                TapHandler {
                                    id: press
                                    onTapped: bridge.requestPenColor(swatch.swatchColor)
                                }
                            }
                        }
                    }

                    Item { width: Math.max(0, parent.width - 56 - 232 - 66 - WgrTheme.sm * 3); height: 1 }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 66; height: 24; radius: WgrTheme.rPill
                        color: WgrTheme.t.surfaceInset
                        border.width: 1
                        border.color: WgrTheme.t.groupBorder
                        Text {
                            anchors.centerIn: parent
                            text: String(bridge.currentColor).toUpperCase()
                            font { family: WgrTheme.monoFamily; pixelSize: 10; weight: Font.DemiBold }
                            color: WgrTheme.t.text
                        }
                    }
                }

                Row {
                    width: parent.width
                    height: 26
                    spacing: WgrTheme.sm

                    Text {
                        text: "默认线宽"
                        font { family: WgrTheme.fontFamily; pixelSize: 12 }
                        color: WgrTheme.t.textDim
                        anchors.verticalCenter: parent.verticalCenter
                        width: 56
                    }

                    WgrSlider {
                        id: penWidthSlider
                        objectName: "penWidthSlider"
                        width: parent.width - 56 - 70 - WgrTheme.sm * 2
                        from: 1
                        to: 60
                        value: 4.0
                        anchors.verticalCenter: parent.verticalCenter
                        onValueChanged: {
                            if (page.syncingWidth) return
                            const w = Math.round(value * 10) / 10
                            if (Math.abs(w - bridge.brushWidth) > 0.01) {
                                page.syncingWidth = true
                                bridge.requestPenWidth(w)
                                if (Math.abs(penWidthSlider.value - w) > 0.001)
                                    penWidthSlider.value = w
                                page.syncingWidth = false
                            }
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 70; height: 24; radius: WgrTheme.rPill
                        color: WgrTheme.t.surfaceInset
                        border.width: 1
                        border.color: WgrTheme.t.groupBorder
                        Text {
                            anchors.centerIn: parent
                            text: Number(bridge.brushWidth).toFixed(1) + " px"
                            font { family: WgrTheme.monoFamily; pixelSize: 11; weight: Font.DemiBold }
                            color: WgrTheme.t.text
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 44
                    radius: WgrTheme.rControl
                    color: WgrTheme.t.surfaceInset
                    border.width: 1
                    border.color: WgrTheme.t.groupBorder

                    Canvas {
                        id: preview
                        anchors.centerIn: parent
                        width: parent.width - 12
                        height: parent.height - 4
                        onPaint: {
                            const ctx = getContext("2d");
                            ctx.clearRect(0, 0, width, height);
                            ctx.globalAlpha = 1.0;
                            ctx.strokeStyle = Qt.rgba(WgrTheme.t.stroke.r, WgrTheme.t.stroke.g,
                                                      WgrTheme.t.stroke.b, WgrTheme.dark ? 0.45 : 0.7);
                            ctx.lineWidth = 1;
                            ctx.setLineDash([3, 5]);
                            ctx.beginPath();
                            ctx.moveTo(8, height / 2);
                            ctx.lineTo(width - 8, height / 2);
                            ctx.stroke();
                            ctx.setLineDash([]);
                            // UI-5: keep wide (up to 60 px) preview stroke inside tray
                            const rawW = Math.max(1, Math.min(60, bridge.brushWidth));
                            const previewW = Math.max(1.5, Math.min(30, 1.2 + rawW * 0.44));
                            const previewAmp = Math.max(1.2, Math.min(8, (height - previewW) / 2 - 3));
                            ctx.strokeStyle = bridge.currentColor;
                            ctx.lineWidth = previewW;
                            ctx.lineCap = "round";
                            ctx.lineJoin = "round";
                            ctx.beginPath();
                            for (let x = 8; x <= width - 8; x += 2) {
                                const y = height / 2 + Math.sin(x * 0.042) * previewAmp;
                                if (x === 8) ctx.moveTo(x, y); else ctx.lineTo(x, y);
                            }
                            ctx.stroke();
                        }
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                        Connections {
                            target: bridge
                            function onCurrentColorChanged() { preview.requestPaint() }
                            function onBrushWidthChanged() { preview.requestPaint() }
                        }
                        Connections {
                            target: WgrTheme
                            function onDarkChanged() { preview.requestPaint() }
                        }
                        Component.onCompleted: requestPaint()
                    }
                }

                WgrSettingRow {
                    objectName: "rowResetPen"
                    showDivider: true
                    title: "恢复默认笔触"
                    description: "颜色 #FF3B30 · 线宽 4.0 px"
                    control: WgrButton {
                        objectName: "buttonResetPen"
                        text: "恢复默认"
                        onClicked: bridge.requestResetPenDefaults()
                    }
                }
            }
        }

        Rectangle {
            width: parent.width
            height: c3.height + WgrTheme.xl
            radius: WgrTheme.rPanel
            color: WgrTheme.t.settingsCard
            border.width: 1
            border.color: WgrTheme.t.glassOutline

            Rectangle {
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
                height: 1
                radius: 1
                color: WgrTheme.t.glassRimTop
                opacity: WgrTheme.dark ? 0.30 : 0.75
            }

            Column {
                id: c3
                x: WgrTheme.md
                y: WgrTheme.md
                width: parent.width - WgrTheme.md * 2
                spacing: 2

                Row {
                    height: 22
                    spacing: 6
                    Rectangle {
                        width: 3; height: 12; radius: 1.5
                        anchors.verticalCenter: parent.verticalCenter
                        color: WgrTheme.t.accent
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "笔刷行为"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                WgrSettingRow {
                    title: "画笔平滑"
                    description: "采样点以中点二次贝塞尔连接"
                    badge: "固定"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "荧光笔"
                    description: "半透明叠加笔触，减少对下层内容遮挡"
                    badge: "固定"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "多指触控"
                    description: "按触点 ID 独立书写与擦除"
                    badge: "固定"
                }
            }
        }
    }
}