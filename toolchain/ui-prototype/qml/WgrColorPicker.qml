import QtQuick

// WGR color picker: ink palette dots + recent row + opacity slider (highlighter).
WgrGlassPanel {
    id: root

    property color currentColor: "#FF3B30"
    property real inkOpacity: 1.0
    signal colorPicked(color c)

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
                    TapHandler { onTapped: root.colorPicked(modelData) }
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
                model: ["#0A84FF", "#30D158", "#BF5AF2"]

                Rectangle {
                    width: 24; height: 24; radius: 12
                    color: modelData
                    opacity: 0.85
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.colorPicked(modelData) }
                }
            }
        }

        Item { width: 1; height: WgrTheme.xs }

        Row { spacing: WgrTheme.md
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
