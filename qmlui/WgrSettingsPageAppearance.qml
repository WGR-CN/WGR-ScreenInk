import QtQuick

// Settings-2 外观：深浅主题真实开关 + 玻璃模式真实选择器 + 玻璃状态/设计规范只读说明。
Item {
    id: page

    readonly property bool liveGlass: bridge.liveBackdrop
    readonly property string glassEffectDesc: page.liveGlass
        ? "实时 GPU 背景模糊（异常时自动回退伪玻璃）"
        : "自包含半透明玻璃材质，未启用系统实时背景模糊"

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
                        text: "主题外观"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                WgrSettingRow {
                    objectName: "rowTheme"
                    title: "深浅主题"
                    description: "手动切换深色或浅色界面并自动保存"
                    control: WgrSwitch {
                        objectName: "switchTheme"
                        checked: WgrTheme.dark
                        onToggled: WgrTheme.toggleTheme()
                    }
                }
                WgrSettingRow {
                    objectName: "rowGlassMode"
                    showDivider: true
                    title: "玻璃渲染模式"
                    description: "自动回退、开启或关闭 GPU 玻璃"
                    control: WgrChoice {
                        objectName: "choiceGlassMode"
                        options: ["自动", "开启", "关闭"]
                        currentIndex: bridge.glassMode === "on" ? 1
                                     : (bridge.glassMode === "off" ? 2 : 0)
                        onChosen: (index) => bridge.requestGlassMode(
                            index === 0 ? "auto" : (index === 1 ? "on" : "off"))
                    }
                }
                WgrSettingRow {
                    showDivider: true
                    title: "跟随系统"
                    description: "当前版本未实现系统主题实时监听"
                    badge: "未实现"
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
                        text: "玻璃效果"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                WgrSettingRow {
                    objectName: "rowGlassStatus"
                    title: "当前玻璃状态"
                    description: page.glassEffectDesc
                    badge: "说明"
                    badgeAccent: page.liveGlass
                }
                WgrSettingRow {
                    showDivider: true
                    title: "材质调节"
                    description: "透明度与模糊参数当前固定"
                    badge: "固定"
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
                        text: "设计规范"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                WgrSettingRow {
                    title: "品牌强调色"
                    description: "浅色 #0E9C94，深色 #2DD4C8"
                    badge: "说明"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "图标描边"
                    description: "统一 1.6 px 线性图标"
                    badge: "说明"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "圆角体系"
                    description: "8 / 14 / 18 px 与 Pill 胶囊"
                    badge: "说明"
                }
            }
        }
    }
}