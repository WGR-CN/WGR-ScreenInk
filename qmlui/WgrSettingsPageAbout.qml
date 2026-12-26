import QtQuick

// Settings-2 关于与维护（UI-5 延续）：保留 4 条“说明”徽标 + 真实诊断与两步确认重置。
Item {
    id: page

    property bool resetConfirm: false
    property bool resetDone: false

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
                        text: "版本信息"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }
                WgrSettingRow {
                    title: "版本信息"
                    description: "WGR-ScreenInk 现代 UI 发行版"
                    badge: "说明"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "构建类型"
                    description: "UI-5 发行版构建，启用 modern 界面"
                    badge: "说明"
                }
                WgrSettingRow {
                    objectName: "rowAutoCheckUpdate"
                    showDivider: true
                    title: "自动检查更新"
                    description: bridge.updateStatus.length > 0 ? bridge.updateStatus
                                                                 : "启动时检查 GitHub 发行版"
                    control: WgrSwitch {
                        objectName: "switchAutoCheckUpdate"
                        checked: bridge.autoCheckUpdate
                        onToggled: bridge.requestAutoCheckUpdate(!bridge.autoCheckUpdate)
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
                        text: "开源许可"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }
                WgrSettingRow {
                    title: "开源许可"
                    description: "GPL-3.0-or-later"
                    badge: "说明"
                }
                WgrSettingRow {
                    showDivider: true
                    title: "项目仓库"
                    description: "github.com/WGR-CN/WGR-ScreenInk"
                    badge: "说明"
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
                        text: "维护与诊断"
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                }

                Rectangle {
                    width: parent.width
                    height: diagCol.height + WgrTheme.lg
                    radius: WgrTheme.rControl
                    color: WgrTheme.t.surfaceInset
                    border.width: 1
                    border.color: WgrTheme.t.groupBorder

                    Column {
                        id: diagCol
                        x: WgrTheme.sm
                        y: WgrTheme.sm
                        width: parent.width - WgrTheme.sm * 2
                        spacing: 2

                        Text {
                            objectName: "diagSettingsPath"
                            width: parent.width
                            text: "配置：" + bridge.settingsPath
                            font { family: WgrTheme.monoFamily; pixelSize: 10 }
                            color: WgrTheme.t.textDim
                            elide: Text.ElideMiddle
                        }
                        Text {
                            objectName: "diagBackend"
                            width: parent.width
                            text: "玻璃：" + bridge.glassMode + " · " + bridge.glassBackend
                                  + (bridge.liveBackdrop ? " · 实时 GPU" : " · 伪玻璃")
                            font { family: WgrTheme.fontFamily; pixelSize: 10 }
                            color: WgrTheme.t.textDim
                            elide: Text.ElideRight
                        }
                        Text {
                            objectName: "diagEngine"
                            width: parent.width
                            text: "引擎：Qt " + bridge.qtVersion + " · " + bridge.appVersion
                                  + " · " + (WgrTheme.dark ? "深色" : "浅色")
                            font { family: WgrTheme.fontFamily; pixelSize: 10 }
                            color: WgrTheme.t.textDim
                            elide: Text.ElideRight
                        }
                    }
                }

                Item {
                    width: parent.width
                    height: 40

                    Column {
                        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                        width: Math.max(120, parent.width - resetButtons.width - WgrTheme.sm)
                        spacing: 1
                        Text {
                            text: "恢复默认设置"
                            font { family: WgrTheme.fontFamily; pixelSize: 12 }
                            color: WgrTheme.t.text
                        }
                        Text {
                            width: parent.width
                            text: "重置主题/笔触/玻璃/启动/放映；不改自启"
                            font { family: WgrTheme.fontFamily; pixelSize: 10 }
                            color: WgrTheme.t.textDim
                            elide: Text.ElideRight
                        }
                    }

                    Row {
                        id: resetButtons
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        spacing: WgrTheme.xs

                        WgrButton {
                            objectName: "buttonResetSettings"
                            visible: !page.resetConfirm
                            text: "恢复默认"
                            onClicked: { page.resetConfirm = true; page.resetDone = false }
                        }
                        WgrButton {
                            objectName: "buttonConfirmReset"
                            visible: page.resetConfirm
                            text: "确认重置"
                            danger: true
                            onClicked: {
                                page.resetConfirm = false
                                page.resetDone = true
                                bridge.requestResetSettings()
                            }
                        }
                        WgrButton {
                            objectName: "buttonCancelReset"
                            visible: page.resetConfirm
                            text: "取消"
                            onClicked: page.resetConfirm = false
                        }
                    }
                }

                Text {
                    objectName: "resetDoneText"
                    visible: page.resetDone
                    width: parent.width
                    text: "已恢复默认设置（自启与界面模式保持不变）"
                    font { family: WgrTheme.fontFamily; pixelSize: 10 }
                    color: WgrTheme.t.accentInk
                    elide: Text.ElideRight
                }
            }
        }
    }
}