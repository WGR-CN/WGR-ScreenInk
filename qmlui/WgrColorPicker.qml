import QtQuick

// WGR color picker (UI-2): glass ink swatches, selection ring + check,
// recent row and current-ink footer. Panel width 280 keeps six 36px swatches
// on the 8px grid without overflowing (old 264px panel clipped the last one).
WgrGlassPanel {
    id: root

    property color currentColor: WgrTheme.inkColors[0]
    property real inkOpacity: 1.0
    property bool showOpacity: true    // 生产集成：Overlay 无墨迹透明度属性，宿主可置 false 隐藏该行
    // last-used ink colors, most recent first; injectable for persistence
    property var recentColors: ["#0A84FF", "#30D158", "#BF5AF2"]
    signal colorPicked(color c)

    function canon(c) { return String(c).toUpperCase() }
    function noteColorUsed(c) {
        const key = canon(c)
        const next = [key].concat(root.recentColors.filter(x => canon(x) !== key))
        root.recentColors = next.slice(0, 3)
    }
    // UI-5：打开面板时把当前墨水同步进“最近使用”，避免设置中心选过的颜色缺席
    function syncRecentFromCurrent() {
        const key = canon(root.currentColor)
        if (root.recentColors.length > 0 && canon(root.recentColors[0]) === key) return
        root.recentColors = [key].concat(root.recentColors.filter(x => canon(x) !== key)).slice(0, 3)
    }
    onVisibleChanged: if (visible) syncRecentFromCurrent()
    function hexName() {
        return String(root.currentColor).toUpperCase()
    }

    width: 280
    height: root.showOpacity ? 200 : 168
    radius: WgrTheme.rPanel

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - WgrTheme.md * 2
        spacing: WgrTheme.sm

        Row {
            width: parent.width
            height: 18
            spacing: WgrTheme.sm

            Rectangle {   // brand accent tick
                width: 3; height: 12; radius: 1.5
                color: WgrTheme.t.accent
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: titleText
                text: "批注颜色"
                font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
            }
            Item {
                width: Math.max(0, parent.width - 3 - titleText.implicitWidth
                                   - countText.implicitWidth - WgrTheme.sm * 3)
                height: 1
            }
            Text {
                id: countText
                text: "6 色"
                font { family: WgrTheme.fontFamily; pixelSize: 10 }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        Row {
            spacing: WgrTheme.sm
            Repeater {
                model: WgrTheme.inkColors

                Rectangle {
                    id: swatch
                    readonly property bool selected: String(root.currentColor).toLowerCase()
                                                   === String(modelData).toLowerCase()
                    width: 36; height: 36; radius: 18
                    color: modelData
                    border.width: 1
                    border.color: selected ? WgrTheme.t.accent : Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.22 : 0.55)
                    scale: press.pressed ? 0.93 : (pick.hovered ? 1.10 : (selected ? 1.03 : 1.0))
                    Behavior on scale {
                        NumberAnimation {
                            duration: press.pressed ? WgrTheme.durPress : WgrTheme.durHover
                            easing.type: Easing.OutCubic
                        }
                    }
                    Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }

                    // ink-drop top gloss
                    Rectangle {
                        anchors.fill: parent
                        radius: 18
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.30 : 0.42) }
                            GradientStop { position: 0.55; color: Qt.rgba(1, 1, 1, 0.0) }
                        }
                    }

                    // selection ring (outside the 36px swatch, does not touch its geometry)
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -4
                        radius: WgrTheme.rPill
                        color: "transparent"
                        border.color: WgrTheme.t.accent
                        border.width: 2
                        opacity: swatch.selected ? 1 : 0
                        scale: swatch.selected ? 1.0 : 0.92
                        Behavior on opacity { NumberAnimation { duration: WgrTheme.durIndicator } }
                        Behavior on scale { NumberAnimation { duration: WgrTheme.durIndicator; easing.type: Easing.OutCubic } }
                    }

                    WgrIcon {
                        anchors.centerIn: parent
                        name: "check"
                        width: 20; height: 20
                        color: (modelData === "#FF9F0A" || modelData === "#30D158") ? "#1A1D21" : "#FFFFFF"
                        opacity: swatch.selected ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
                    }

                    HoverHandler { id: pick; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        id: press
                        onTapped: {
                            const c = String(modelData)
                            root.colorPicked(c)
                            root.noteColorUsed(c)
                        }
                    }
                }
            }
        }

        Rectangle {   // hairline divider
            width: parent.width
            height: 1
            color: WgrTheme.t.groupBorder
            opacity: 0.8
        }

        Row {
            width: parent.width
            height: 24
            spacing: WgrTheme.sm

            Text {
                text: "最近使用"
                font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
            }
            Row {
                spacing: WgrTheme.sm
                anchors.verticalCenter: parent.verticalCenter
                Repeater {
                    model: root.recentColors

                    Rectangle {
                        readonly property bool isCurrent: String(root.currentColor).toLowerCase()
                                                         === String(modelData).toLowerCase()
                        width: 24; height: 24; radius: 12
                        color: modelData
                        opacity: rec.hovered ? 1.0 : 0.92
                        border.width: isCurrent ? 2 : 1
                        border.color: isCurrent ? WgrTheme.t.accent
                                                : Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.22 : 0.50)
                        scale: rec.pressed ? 0.90 : (rec.hovered ? 1.14 : (isCurrent ? 1.06 : 1.0))
                        Behavior on scale { NumberAnimation { duration: WgrTheme.durHover; easing.type: Easing.OutCubic } }
                        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
                        Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }
                        HoverHandler { id: rec; cursorShape: Qt.PointingHandCursor }
                        TapHandler {
                            onTapped: {
                                // 先发出选色信号再重排最近颜色：重排会重建该 Repeater
                                // 的委托上下文，之后不能再访问上下文中的 root。
                                const c = String(modelData)
                                root.colorPicked(c)
                                root.noteColorUsed(c)
                            }
                        }
                    }
                }
            }
        }

        Row {
            visible: root.showOpacity
            width: parent.width
            height: 24
            spacing: WgrTheme.md
            Text {
                text: "透明度"
                font { family: WgrTheme.fontFamily; pixelSize: 12 }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
                width: 56
            }
            WgrSlider {
                width: 150
                from: 0.15; to: 1.0
                value: root.inkOpacity
                onValueChanged: root.inkOpacity = value
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        // current-ink readout keeps the panel balanced in production (no opacity row)
        Row {
            width: parent.width
            height: 18
            spacing: WgrTheme.sm

            Rectangle {
                width: 12; height: 12; radius: 6
                color: root.currentColor
                border.width: 1
                border.color: WgrTheme.t.glassRimSide
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: inkLabel
                text: "当前墨水"
                font { family: WgrTheme.fontFamily; pixelSize: 11 }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
            }
            Item {
                width: Math.max(0, parent.width - 12 - inkLabel.implicitWidth
                                   - hexLabel.implicitWidth - WgrTheme.sm * 3)
                height: 1
            }
            Text {
                id: hexLabel
                text: root.hexName()
                font { family: WgrTheme.monoFamily; pixelSize: 11; weight: Font.DemiBold }
                color: WgrTheme.t.text
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
}