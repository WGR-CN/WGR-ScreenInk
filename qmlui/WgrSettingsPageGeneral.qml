import QtQuick

// Settings-2 通用：开机自启（真实开关）+ 启动收起 + 放映自动联动（真实选择器）
// 其余 4 条为只读行为说明（保留旧 UI-3 的 4 个“说明”徽标契约）。
Item {
    id: page

    width: parent ? parent.width : 420
    height: col.height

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
                        text: "基础行为"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                WgrSettingRow {
                    objectName: "rowAutostart"
                    title: "开机自启"
                    description: "登录 Windows 后自动启动 LumaInk"
                    control: WgrSwitch {
                        objectName: "switchAutostart"
                        checked: bridge.autostart
                        onToggled: bridge.autostartToggleRequested()
                    }
                }
                WgrSettingRow {
                    objectName: "rowStartupCollapsed"
                    showDivider: true
                    title: "启动时收起"
                    description: "下次启动生效，收起后停靠两侧箭头"
                    control: WgrChoice {
                        objectName: "choiceStartupCollapsed"
                        options: ["收起", "展开"]
                        currentIndex: bridge.startupCollapsed ? 0 : 1
                        onChosen: (index) => bridge.requestStartupCollapsed(index === 0)
                    }
                }
                WgrSettingRow {
                    showDivider: true
                    title: "退出方式"
                    description: "仅可通过托盘菜单退出程序"
                    badge: "说明"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "窗口置顶"
                    description: "批注层与工具栏保持置顶"
                    badge: "说明"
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
                        text: "窗口行为"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                WgrSettingRow {
                    objectName: "rowSlideshowAuto"
                    title: "放映自动联动"
                    description: "PowerPoint 放映时自动贴边并翻页"
                    control: WgrChoice {
                        objectName: "choiceSlideshowAuto"
                        options: ["自动", "不联动"]
                        currentIndex: bridge.slideshowAuto ? 0 : 1
                        onChosen: (index) => bridge.requestSlideshowAuto(index === 0)
                    }
                }
                WgrSettingRow {
                    showDivider: true
                    title: "贴边停靠"
                    description: "工具栏贴屏幕底部，收起后停靠两侧"
                    badge: "说明"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "放映贴边"
                    description: "放映时工具栏贴合屏幕底缘显示"
                    badge: "说明"
                }
            }
        }
    }
}