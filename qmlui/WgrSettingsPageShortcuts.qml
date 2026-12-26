import QtQuick

// Settings-2 快捷键：如实列出 Overlay / 全局热键已实现的固定映射 + 可配置性审计结论。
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
                        text: "批注与编辑"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }
                WgrSettingRow {
                    title: "切换批注 / 鼠标"
                    description: "Ctrl+Alt+D（系统全局热键）"
                    badge: "固定"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "切回鼠标模式"
                    description: "Esc（批注层获得焦点时）"
                    badge: "固定"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "撤销 / 重做"
                    description: "Ctrl+Z / Ctrl+Y 或 Ctrl+Shift+Z"
                    badge: "固定"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "清空画布"
                    description: "Delete 或 Backspace（批注层获得焦点时）"
                    badge: "固定"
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
                        text: "放映辅助"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }
                WgrSettingRow {
                    title: "下一页"
                    description: "PageDown / → / 空格"
                    badge: "固定"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "上一页"
                    description: "PageUp / ←"
                    badge: "固定"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "自定义与冲突检测"
                    description: "当前版本未实现快捷键自定义与冲突检测"
                    badge: "未实现"
                }
            }
        }
    }
}