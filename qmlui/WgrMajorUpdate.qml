import QtQuick

// LumaInk v1.3 重大更新弹窗：与批注栏/设置中心同款 WgrGlassPanel 液态玻璃材质。
// 启动后每个版本首次显示；底部固定两个选项：
// - 忽略本次：仅关闭本次，不写配置，下次启动仍显示；
// - 不再提示：宿主写入 ui/majorUpdateDismissedVersion=1.3，本版本后续启动跳过。
Item {
    id: root
    objectName: "wgrMajorUpdate"
    width: 560
    height: 560

    property bool darkMode: true
    readonly property bool liquidGlass: true
    signal ignoreRequested()
    signal neverRemindRequested()

    onDarkModeChanged: WgrTheme.dark = darkMode
    Component.onCompleted: WgrTheme.dark = darkMode

    component ActionButton: Item {
        id: btn
        property string label: ""
        property string btnObjectName: ""
        property bool primary: false
        signal clicked()
        width: 230
        height: 44
        objectName: btnObjectName
        scale: tap.pressed ? 0.97 : 1.0
        Behavior on scale {
            NumberAnimation {
                duration: tap.pressed ? WgrTheme.durPress : WgrTheme.durHover
                easing.type: Easing.OutCubic
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: 12
            color: btn.primary
                   ? (tap.pressed ? WgrTheme.t.rowPress
                                  : (hover.hovered ? WgrTheme.t.accentHalo : WgrTheme.t.accentSoft))
                   : (tap.pressed ? WgrTheme.t.rowPress
                                  : (hover.hovered ? WgrTheme.t.rowHover : WgrTheme.t.surfaceInset))
            border.width: 1
            border.color: btn.primary
                          ? WgrTheme.t.accentBorder
                          : (hover.hovered ? WgrTheme.t.glassOutlineStrong : WgrTheme.t.groupBorder)
            Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
            Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }

            Rectangle {
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
                height: parent.height * 0.44
                radius: 11
                opacity: btn.primary ? 0.34 : 0.18
                gradient: Gradient {
                    GradientStop { position: 0.0; color: WgrTheme.t.glassSheenTop }
                    GradientStop { position: 1.0; color: "transparent" }
                }
            }
        }

        Text {
            anchors.centerIn: parent
            text: btn.label
            font {
                family: WgrTheme.fontFamily
                pixelSize: 13
                weight: btn.primary ? Font.DemiBold : Font.Medium
            }
            color: btn.primary ? WgrTheme.t.accentInk : WgrTheme.t.text
        }

        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        TapHandler { id: tap; onTapped: btn.clicked() }
    }

    WgrGlassPanel {
        id: panel
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.topMargin: 14
        anchors.bottomMargin: 18
        radius: WgrTheme.rGlass
    }

    Item {
        x: 42
        y: 38
        width: 476
        height: 480

        // ---- 标题栏 ----
        Rectangle {
            id: iconTile
            width: 42; height: 42
            radius: 12
            color: WgrTheme.t.accentSoft
            border.width: 1
            border.color: WgrTheme.t.accentBorder
            WgrIcon {
                anchors.centerIn: parent
                width: 24; height: 24
                name: "info"
                color: WgrTheme.t.accent
            }
        }
        Column {
            x: 54
            y: 1
            width: 320
            spacing: 2
            Text {
                text: "重大更新"
                font { family: WgrTheme.fontFamily; pixelSize: 20; weight: Font.DemiBold }
                color: WgrTheme.t.text
            }
            Text {
                text: "LumaInk v1.3"
                font { family: WgrTheme.fontFamily; pixelSize: 11; weight: Font.Normal }
                color: WgrTheme.t.textDim
            }
        }
        Rectangle {
            anchors.right: parent.right
            y: 10
            width: 82; height: 24
            radius: WgrTheme.rPill
            color: WgrTheme.t.accentSoft
            border.width: 1
            border.color: WgrTheme.t.accentBorder
            Text {
                anchors.centerIn: parent
                text: "本次更新"
                font { family: WgrTheme.fontFamily; pixelSize: 10; weight: Font.DemiBold }
                color: WgrTheme.t.accentInk
            }
        }

        Text {
            y: 54
            text: "本次改动较大，建议先了解以下内容："
            font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.Normal }
            color: WgrTheme.t.textDim
        }

        // ---- 更新内容 ----
        Column {
            x: 0; y: 82
            width: 476
            spacing: 7

            component UpdateCard: Rectangle {
                id: card
                property string indexText: ""
                property string titleText: ""
                property string bodyText: ""
                width: 476
                height: 56
                radius: 12
                color: WgrTheme.t.surfaceInset
                border.width: 1
                border.color: WgrTheme.t.groupBorder

                Rectangle {
                    x: 12; y: 15
                    width: 26; height: 26; radius: 13
                    color: WgrTheme.t.accentSoft
                    border.width: 1
                    border.color: WgrTheme.t.accentBorder
                    Text {
                        anchors.centerIn: parent
                        text: card.indexText
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.accentInk
                    }
                }
                Column {
                    x: 50; y: 7
                    width: 410
                    spacing: 2
                    Text {
                        text: card.titleText
                        font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                    Text {
                        width: 410
                        text: card.bodyText
                        wrapMode: Text.WordWrap
                        lineHeight: 1.15
                        font { family: WgrTheme.fontFamily; pixelSize: 10; weight: Font.Normal }
                        color: WgrTheme.t.textDim
                    }
                }
            }

            UpdateCard {
                indexText: "1"
                titleText: "品牌全新升级"
                bodyText: "软件更名为 LumaInk，启用青蓝玻璃质感新图标；版本标识精简为“LumaInk v1.3”。"
            }
            UpdateCard {
                indexText: "2"
                titleText: "深浅主题跟随系统"
                bodyText: "默认跟随 Windows 深浅色并实时切换；在设置 → 外观中可关闭后手动选择。"
            }
            UpdateCard {
                indexText: "3"
                titleText: "托盘新增“重启 LumaInk”"
                bodyText: "托盘右键可一键受控重启；非托盘退出的关闭仍由守护进程自动拉起。"
            }
            UpdateCard {
                indexText: "4"
                titleText: "设置中心外观精简"
                bodyText: "移除“设计规范”信息模块，保留主题、跟随系统与玻璃效果等常用设置。"
            }
        }

        Text {
            y: 340
            width: 476
            wrapMode: Text.WordWrap
            lineHeight: 1.2
            text: "选择“忽略本次”后，下次启动仍会提示；选择“不再提示”后不再显示本弹窗。"
            font { family: WgrTheme.fontFamily; pixelSize: 11; weight: Font.Normal }
            color: WgrTheme.t.textDim
        }

        // ---- 底部两个选项 ----
        ActionButton {
            x: 0; y: 414
            label: "忽略本次"
            btnObjectName: "btnIgnoreOnce"
            primary: false
            onClicked: root.ignoreRequested()
        }
        ActionButton {
            x: 246; y: 414
            label: "不再提示"
            btnObjectName: "btnNeverRemind"
            primary: true
            onClicked: root.neverRemindRequested()
        }
    }
}