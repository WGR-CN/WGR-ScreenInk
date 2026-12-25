import QtQuick

// WGR settings center: glass nav rail + grouped cards + switches.
WgrGlassPanel {
    id: root

    property int navIndex: 0
    width: 640
    height: 420
    radius: WgrTheme.rPanel

    readonly property var navItems: ["通用", "外观", "手势", "关于"]
    readonly property var cardTitles: [
        ["基础行为", "放映联动", "退出方式"],
        ["主题外观", "玻璃效果", "工具栏位置"],
        ["触控书写", "多指橡皮", "防误触"],
        ["版本信息", "开源许可", "检查更新"]
    ]

    // left navigation rail
    Rectangle {
        id: rail
        x: WgrTheme.md
        y: WgrTheme.md
        width: 172
        height: parent.height - WgrTheme.md * 2
        radius: WgrTheme.rControl
        color: WgrTheme.dark ? Qt.rgba(1, 1, 1, 0.045) : Qt.rgba(0, 0, 0, 0.035)

        Column {
            anchors { fill: parent; margins: WgrTheme.sm }
            spacing: 2

            Repeater {
                model: root.navItems

                Item {
                    width: parent.width
                    height: 40
                    Rectangle {
                        anchors.fill: parent
                        radius: WgrTheme.rControl
                        color: root.navIndex === index ? WgrTheme.t.accentSoft
                                                       : (hover.hovered ? WgrTheme.t.hoverLayer : "transparent")
                        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                    }
                    Rectangle {   // active dot
                        x: 0
                        anchors.verticalCenter: parent.verticalCenter
                        width: 3; height: 16; radius: 1.5
                        color: WgrTheme.t.accent
                        opacity: root.navIndex === index ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
                    }
                    Text {
                        x: WgrTheme.md
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        font { family: WgrTheme.fontFamily; pixelSize: 13
                               weight: root.navIndex === index ? Font.DemiBold : Font.Normal }
                        color: root.navIndex === index ? WgrTheme.t.accent : WgrTheme.t.text
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.navIndex = index }
                }
            }
        }
    }

    // right card area
    Column {
        x: rail.x + rail.width + WgrTheme.md
        y: WgrTheme.md
        width: parent.width - x - WgrTheme.md
        spacing: WgrTheme.md

        Repeater {
            model: root.cardTitles[root.navIndex]

            Rectangle {
                width: parent.width
                height: cardColumn.height + WgrTheme.md * 2
                radius: WgrTheme.rControl
                color: WgrTheme.t.surface
                border.color: WgrTheme.t.stroke

                Column {
                    id: cardColumn
                    x: WgrTheme.lg
                    y: WgrTheme.md
                    width: parent.width - WgrTheme.lg * 2
                    spacing: WgrTheme.sm

                    Text {
                        text: modelData
                        font { family: WgrTheme.fontFamily; pixelSize: 13; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }

                    // representative rows per card
                    Repeater {
                        model: 2

                        Row {
                            width: parent.width
                            spacing: WgrTheme.md

                            Text {
                                width: parent.width - 60
                                text: index === 0
                                      ? (cardColumn.children.length > 0 ? "启用相关选项" : "")
                                      : "跟随系统设置"
                                font { family: WgrTheme.fontFamily; pixelSize: 12 }
                                color: WgrTheme.t.textDim
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                            }
                            WgrSwitch {
                                anchors.verticalCenter: parent.verticalCenter
                                checked: index === 0
                            }
                        }
                    }
                }
            }
        }

        // version stamp from the C++ bridge (QML <- C++ readout demo)
        Rectangle {
            width: parent.width
            height: 44
            radius: WgrTheme.rControl
            color: WgrTheme.t.accentSoft
            Text {
                x: WgrTheme.lg
                anchors.verticalCenter: parent.verticalCenter
                text: "WGR-ScreenInk " + bridge.appVersion + "   ·   Phase 6 UI Prototype   ·   commit " + bridge.commitId
                font { family: WgrTheme.fontFamily; pixelSize: 12 }
                color: WgrTheme.t.accent
            }
        }
    }
}
