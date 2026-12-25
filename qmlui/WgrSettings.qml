import QtQuick

// WGR settings center: glass nav rail + grouped cards + switches.
WgrGlassPanel {
    id: root

    property int navIndex: 0
    // version stamp injected by the host scene (component stays bridge-free)
    property string versionText: "v1.1"
    property string buildLabel: "Production"
    width: 640
    height: 420
    radius: WgrTheme.rPanel

    readonly property var navItems: ["通用", "外观", "手势", "关于"]
    // card titles per nav page (array of string arrays - QML-safe data)
    readonly property var cardTitles: [
        ["基础行为", "主题外观"],
        ["手势输入", "窗口行为"],
        ["触控书写", "防误触"],
        ["版本信息", "开源许可"]
    ]
    // setting rows per card as "label|description" strings (QML-safe, no object literals)
    readonly property var cardRows: [
        ["开机自启|登录 Windows 后自动启动 WGR", "放映联动|PowerPoint 放映时自动贴边与翻页", "退出方式|仅通过托盘菜单退出程序"],
        ["深浅主题|跟随系统设置或手动切换", "玻璃效果|GPU 实时背景模糊，低性能设备自动降级"],
        ["触控书写|优先触控，兼容键鼠与数位板", "多指手势|双指橡皮与手掌屏蔽"],
        ["窗口置顶|批注层始终位于内容之上", "贴边停靠|工具栏自动贴屏幕下缘"],
        ["触控书写|优先触控，兼容键鼠与数位板", "多指手势|双指橡皮与手掌屏蔽"],
        ["防误触|多指识别与手掌屏蔽", "边缘保护|贴边书写时避免误触"],
        ["版本信息|WGR-ScreenInk 现代 UI 候选版", "构建类型|独立候选构建，不影响生产 classic"],
        ["开源许可|GPL-3.0-or-later", "项目仓库|github.com/WGR-CN/WGR-ScreenInk"]
    ]

    // 仅对已有真实后端的状态显示开关，其余行保持说明文本
    function isSwitchable(navIdx, cardIdx, rowIdx) {
        return navIdx === 0 && ((cardIdx === 0 && rowIdx === 0) || (cardIdx === 1 && rowIdx === 0))
    }
    function switchChecked(navIdx, cardIdx, rowIdx) {
        if (navIdx === 0 && cardIdx === 0 && rowIdx === 0) return bridge.autostart
        if (navIdx === 0 && cardIdx === 1 && rowIdx === 0) return WgrTheme.dark
        return false
    }
    function toggleRow(navIdx, cardIdx, rowIdx) {
        if (navIdx === 0 && cardIdx === 0 && rowIdx === 0) bridge.autostartToggleRequested()
        else if (navIdx === 0 && cardIdx === 1 && rowIdx === 0) WgrTheme.toggleTheme()
    }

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
                readonly property int cardIdx: index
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

                    // setting rows: "label|description" string -> split for display
                    Repeater {
                        model: root.cardRows[root.navIndex * 2 + cardIdx]

                        Row {
                            width: parent.width
                            spacing: WgrTheme.md

                            Column {
                                width: root.isSwitchable(root.navIndex, cardIdx, index)
                                       ? parent.width - 60 : parent.width
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2

                                Text {
                                    text: modelData.split("|")[0]
                                    font { family: WgrTheme.fontFamily; pixelSize: 12 }
                                    color: WgrTheme.t.text
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.split("|")[1]
                                    font { family: WgrTheme.fontFamily; pixelSize: 11 }
                                    color: WgrTheme.t.textDim
                                    elide: Text.ElideRight
                                }
                            }
                            WgrSwitch {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: root.isSwitchable(root.navIndex, cardIdx, index)
                                checked: root.switchChecked(root.navIndex, cardIdx, index)
                                onToggled: root.toggleRow(root.navIndex, cardIdx, index)
                            }
                        }
                    }
                }
            }
        }

        // version stamp injected via versionText / buildLabel properties
        Rectangle {
            width: parent.width
            height: 44
            radius: WgrTheme.rControl
            color: WgrTheme.t.accentSoft
            Text {
                x: WgrTheme.lg
                anchors.verticalCenter: parent.verticalCenter
                text: "WGR-ScreenInk " + root.versionText + "   ·   " + root.buildLabel
                font { family: WgrTheme.fontFamily; pixelSize: 12 }
                color: WgrTheme.t.accent
            }
        }
    }
}
