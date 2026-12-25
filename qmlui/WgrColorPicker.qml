import QtQuick

// WGR color picker: ink palette dots + recent row + opacity slider (highlighter).
WgrGlassPanel {
    id: root

    property color currentColor: WgrTheme.inkColors[0]
    property real inkOpacity: 1.0
    property bool showOpacity: true    // 生产集成：Overlay 无墨迹透明度属性，宿主可置 false 隐藏该行
    // last-used ink colors, most recent first; injectable for persistence
    property var recentColors: ["#0A84FF", "#30D158", "#BF5AF2"]
    signal colorPicked(color c)

    function noteColorUsed(c) {
        const next = [String(c)].concat(root.recentColors.filter(x => x !== String(c)))
        root.recentColors = next.slice(0, 3)
    }

    width: 264
    height: 168
    radius: WgrTheme.rPanel

    Column {
        anchors.fill: parent
        anchors.margins: WgrTheme.md
        spacing: WgrTheme.sm

        Text {
            text: "批注颜色"
            font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
            color: WgrTheme.t.textDim
        }

        Row { spacing: WgrTheme.sm
            Repeater {
                model: WgrTheme.inkColors

                Rectangle {
                    width: 36; height: 36; radius: 18
                    color: modelData
                    scale: pick.hovered ? 1.12 : 1.0
                    Behavior on scale { NumberAnimation { duration: WgrTheme.durHover; easing.type: Easing.OutCubic } }

                    Rectangle {   // selection ring
                        anchors.fill: parent
                        radius: 18
                        color: "transparent"
                        border.color: WgrTheme.t.text
                        border.width: root.currentColor === modelData ? 2 : 0
                        anchors.margins: -4
                        opacity: root.currentColor === modelData ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
                    }
                    HoverHandler { id: pick; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: {
                            root.noteColorUsed(modelData)
                            root.colorPicked(modelData)
                        }
                    }
                }
            }
        }

        Text {
            text: "最近使用"
            font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
            color: WgrTheme.t.textDim
        }

        Row { spacing: WgrTheme.sm
            Repeater {
                model: root.recentColors

                Rectangle {
                    width: 24; height: 24; radius: 12
                    color: modelData
                    opacity: 0.85
                    scale: rec.hovered ? 1.15 : 1.0
                    Behavior on scale { NumberAnimation { duration: WgrTheme.durHover; easing.type: Easing.OutCubic } }
                    HoverHandler { id: rec; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.colorPicked(modelData) }
                }
            }
        }

        Item { width: 1; height: WgrTheme.xs }

        Row { spacing: WgrTheme.md
            visible: root.showOpacity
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
    }
}
