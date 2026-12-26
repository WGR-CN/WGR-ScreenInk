import QtQuick

// WGR main function menu (UI-2): 240-wide liquid-glass card with icon tiles,
// trailing state badges and a distinct destructive action. Production actions only.
// NOTE: Repeater model stays independent of theme/autostart so delegates are not
// rebuilt when those states toggle (keeps open-menu clicks stable).
WgrGlassPanel {
    id: root

    signal itemClicked(string action)

    // 生产功能菜单：放映模式显示"退出放映"，普通模式显示开机自启/设置/切换主题/退出。
    height: 40 * (bridge.slideshow ? 2 : 4) + WgrTheme.xs * 2 + WgrTheme.md * 2
    width: 240
    radius: WgrTheme.rPanel

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - WgrTheme.sm * 2
        spacing: WgrTheme.xs

        Repeater {
            model: bridge.slideshow
                   ? [ { name: "退出放映", icon: "cursor", danger: false },
                       { name: "退出 WGR", icon: "close", danger: true } ]
                   : [ { name: "开机自启", icon: "check", danger: false },
                       { name: "设置", icon: "settings", danger: false },
                       { name: "切换主题", icon: "theme", danger: false },
                       { name: "退出 WGR", icon: "close", danger: true } ]

            Item {
                id: rowItem
                readonly property bool checkedState: modelData.name === "开机自启" && bridge.autostart
                readonly property string badge:
                    modelData.name === "设置" ? "›"
                    : (modelData.name === "切换主题" ? (WgrTheme.dark ? "切到浅色" : "切到深色")
                    : (checkedState ? "已开启" : ""))
                readonly property bool hasPillBadge: checkedState

                width: parent.width
                height: 40

                Rectangle {   // hover / press capsule
                    anchors.fill: parent
                    radius: WgrTheme.rControl
                    color: modelData.danger
                           ? (tap.pressed ? Qt.rgba(WgrTheme.t.danger.r, WgrTheme.t.danger.g,
                                                    WgrTheme.t.danger.b, 0.18)
                                          : (hover.hovered ? WgrTheme.t.dangerSoft : "transparent"))
                           : (tap.pressed ? WgrTheme.t.rowPress
                                          : (hover.hovered ? WgrTheme.t.rowHover : "transparent"))
                    border.width: (hover.hovered || tap.pressed) ? 1 : 0
                    border.color: modelData.danger ? WgrTheme.t.dangerBorder : WgrTheme.t.glassRimSide
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                }

                // leading icon tile (8px inset, 28px tile, 8px gap -> text at 44)
                Rectangle {
                    x: WgrTheme.sm
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28; height: 28; radius: WgrTheme.rControl
                    color: modelData.danger
                           ? WgrTheme.t.dangerSoft
                           : (rowItem.checkedState ? WgrTheme.t.accentSoft : WgrTheme.t.surfaceInset)
                    border.width: 1
                    border.color: modelData.danger
                                  ? WgrTheme.t.dangerBorder
                                  : (rowItem.checkedState ? WgrTheme.t.accentBorder : WgrTheme.t.groupBorder)
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                    WgrIcon {
                        anchors.centerIn: parent
                        name: modelData.icon
                        width: 20; height: 20
                        color: modelData.danger
                               ? WgrTheme.t.danger
                               : (rowItem.checkedState ? WgrTheme.t.accentInk : WgrTheme.t.textDim)
                    }
                }

                Text {
                    x: 44
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.name
                    font {
                        family: WgrTheme.fontFamily
                        pixelSize: 14
                        weight: (rowItem.checkedState || modelData.danger) ? Font.DemiBold : Font.Normal
                    }
                    color: modelData.danger ? WgrTheme.t.danger : WgrTheme.t.text
                }

                // trailing state badge / chevron
                Rectangle {
                    visible: rowItem.hasPillBadge
                    anchors.right: parent.right
                    anchors.rightMargin: WgrTheme.sm
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48; height: 22; radius: WgrTheme.rPill
                    color: WgrTheme.t.accentSoft
                    border.width: 1
                    border.color: WgrTheme.t.accentBorder
                    Row {
                        anchors.centerIn: parent
                        spacing: 3
                        Rectangle { width: 5; height: 5; radius: 2.5; color: WgrTheme.t.accent; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: "已开启"
                            font { family: WgrTheme.fontFamily; pixelSize: 10; weight: Font.DemiBold }
                            color: WgrTheme.t.accentInk
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
                Text {
                    visible: !rowItem.hasPillBadge && rowItem.badge !== ""
                    anchors.right: parent.right
                    anchors.rightMargin: WgrTheme.md
                    anchors.verticalCenter: parent.verticalCenter
                    text: rowItem.badge
                    font {
                        family: WgrTheme.fontFamily
                        pixelSize: rowItem.badge === "›" ? 18 : 11
                        weight: Font.Normal
                    }
                    color: hover.hovered
                           ? (rowItem.badge === "›" ? WgrTheme.t.accentInk : WgrTheme.t.text)
                           : WgrTheme.t.textDim
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                }

                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { id: tap; onTapped: root.itemClicked(modelData.name) }
            }
        }
    }
}