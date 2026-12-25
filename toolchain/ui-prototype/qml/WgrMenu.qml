import QtQuick

// WGR main function menu: glass card, 240 wide, shortcut captions right-aligned.
WgrGlassPanel {
    id: root

    signal itemClicked(string action)

    height: 40 * 7 + WgrTheme.xs * 2 + WgrTheme.md * 2
    width: 240
    radius: WgrTheme.rPanel

    ListModel {
        id: entries
        ListElement { name: "切换显示器"; icon: "theme"; shortcut: "Ctrl+D"; danger: false }
        ListElement { name: "撤销全部";     icon: "undo";  shortcut: "";      danger: false }
        ListElement { name: "保存批注截图"; icon: "check"; shortcut: "Ctrl+S"; danger: false }
        ListElement { name: "设置中心";     icon: "settings"; shortcut: ",";  danger: false }
        ListElement { name: "隐藏批注层";   icon: "cursor"; shortcut: "Esc";  danger: false }
        ListElement { name: "开机自启设置"; icon: "check"; shortcut: "";      danger: false }
        ListElement { name: "退出 WGR";    icon: "close"; shortcut: "";      danger: true }
    }

    Column {
        anchors.fill: parent
        anchors.margins: WgrTheme.md
        spacing: WgrTheme.xs

        Repeater {
            model: entries

            Item {
                width: parent.width
                height: 40
                Rectangle {
                    anchors.fill: parent
                    radius: WgrTheme.rControl
                    color: hover.hovered
                           ? (model.danger ? Qt.rgba(0.9, 0.28, 0.3, 0.12) : WgrTheme.t.hoverLayer)
                           : "transparent"
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                }
                WgrIcon {
                    id: ic
                    x: WgrTheme.md
                    anchors.verticalCenter: parent.verticalCenter
                    name: model.icon
                    color: model.danger ? WgrTheme.t.danger : WgrTheme.t.textDim
                }
                Text {
                    x: 48
                    anchors.verticalCenter: parent.verticalCenter
                    text: model.name
                    font.family: WgrTheme.fontFamily
                    font.pixelSize: 14
                    color: model.danger ? WgrTheme.t.danger : WgrTheme.t.text
                }
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: WgrTheme.md
                    anchors.verticalCenter: parent.verticalCenter
                    text: model.shortcut
                    font.family: WgrTheme.monoFamily
                    font.pixelSize: 11
                    color: WgrTheme.t.textDim
                    opacity: 0.8
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.itemClicked(model.name) }
            }
        }
    }
}
