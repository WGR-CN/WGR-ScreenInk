import QtQuick

// WGR 重大更新弹窗（UI-5）：与批注栏/设置中心同款 WgrGlassPanel 液态玻璃材质。
// 启动后首次显示；底部固定两个选项：
// - 忽略本次：仅关闭本次，不写配置，下次启动仍显示；
// - 不再提示：宿主写入 ui/majorUpdateDismissed=true，以后不再显示。
Item {
    id: root
    objectName: "wgrMajorUpdate"
    width: 560
    height: 500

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
        height: 420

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
                text: "WGR-ScreenInk · UI-5 发行版"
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
            x: 0; y: 84
            width: 476
            spacing: 8

            component UpdateCard: Rectangle {
                id: card
                property string indexText: ""
                property string titleText: ""
                property string bodyText: ""
                width: 476
                height: 64
                radius: 12
                color: WgrTheme.t.surfaceInset
                border.width: 1
                border.color: WgrTheme.t.groupBorder

                Rectangle {
                    x: 12; y: 19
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
                    x: 50; y: 10
                    width: 410
                    spacing: 3
                    Text {
                        text: card.titleText
                        font { family: WgrTheme.fontFamily; pixelSize: 13; weight: Font.DemiBold }
                        color: WgrTheme.t.text
                    }
                    Text {
                        width: 410
                        text: card.bodyText
                        wrapMode: Text.WordWrap
                        lineHeight: 1.18
                        font { family: WgrTheme.fontFamily; pixelSize: 11; weight: Font.Normal }
                        color: WgrTheme.t.textDim
                    }
                }
            }

            UpdateCard {
                indexText: "1"
                titleText: "翻页键改用 Liquid Glass 材质"
                bodyText: "屏幕左右两侧翻页条与批注栏采用同款液态玻璃；中间显示“当前页数/总页数”，上下区域翻页。"
            }
            UpdateCard {
                indexText: "2"
                titleText: "批注栏工具顺序调整"
                bodyText: "从左到右依次为：鼠标、圆笔、荧光笔、橡皮，工具切换反馈与点击穿透保持原有行为。"
            }
            UpdateCard {
                indexText: "3"
                titleText: "精简“...”更多菜单"
                bodyText: "移除“退出放映”和“退出 WGR”；仅保留开机自启、设置、切换主题，退出程序请使用托盘菜单。"
            }
        }

        Text {
            y: 310
            width: 476
            text: "选择“忽略本次”后，下次启动仍会提示；选择“不再提示”后不再显示本弹窗。"
            font { family: WgrTheme.fontFamily; pixelSize: 11; weight: Font.Normal }
            color: WgrTheme.t.textDim
        }

        // ---- 底部两个选项 ----
        ActionButton {
            x: 0; y: 358
            label: "忽略本次"
            btnObjectName: "btnIgnoreOnce"
            primary: false
            onClicked: root.ignoreRequested()
        }
        ActionButton {
            x: 246; y: 358
            label: "不再提示"
            btnObjectName: "btnNeverRemind"
            primary: true
            onClicked: root.neverRemindRequested()
        }
    }
}