import QtQuick

// LumaInk v1.3 外观：跟随系统主题（默认开启，实时跟随）+ 手动深浅主题 + 玻璃模式/状态。
// 已移除旧版“设计规范（设计概览）”只读卡片，页面高度随内容自适应。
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
                    objectName: "rowFollowSystem"
                    title: "跟随系统"
                    description: bridge.followSystemTheme
                        ? "自动跟随 Windows 深浅色变化并实时切换"
                        : "已关闭，可按下方开关手动选择主题"
                    control: WgrSwitch {
                        objectName: "switchFollowSystemTheme"
                        checked: bridge.followSystemTheme
                        onToggled: bridge.requestFollowSystemTheme(!bridge.followSystemTheme)
                    }
                }
                WgrSettingRow {
                    objectName: "rowTheme"
                    showDivider: true
                    title: "深浅主题"
                    description: bridge.followSystemTheme
                        ? "当前由系统控制；手动切换会关闭“跟随系统”"
                        : "手动切换深色或浅色界面并自动保存"
                    control: WgrSwitch {
                        objectName: "switchTheme"
                        checked: WgrTheme.dark
                        onToggled: bridge.requestTheme(!WgrTheme.dark)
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
    }
}