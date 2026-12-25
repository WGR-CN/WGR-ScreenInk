import QtQuick

// WGR main function menu: glass card, 240 wide, production actions only.
WgrGlassPanel {
    id: root

    signal itemClicked(string action)

    // 生产功能菜单：放映模式显示"退出放映"，普通模式显示开机自启/设置/切换主题/退出。
    // 内联对象数组（BrushPanel 已验证的 QML 安全模式），不使用 property var 索引。
    height: 40 * (bridge.slideshow ? 2 : 4) + WgrTheme.xs * 2 + WgrTheme.md * 2
    width: 240
    radius: WgrTheme.rPanel

    Column {
        anchors.fill: parent
        anchors.margins: WgrTheme.md
        spacing: WgrTheme.xs

        Repeater {
            model: bridge.slideshow
                   ? [ { name: "退出放映", icon: "close", shortcut: "", danger: false, check: false },
                       { name: "退出 WGR", icon: "close", shortcut: "", danger: true,  check: false } ]
                   : [ { name: "开机自启", icon: "check", shortcut: "", danger: false, check: bridge.autostart },
                       { name: "设置", icon: "settings", shortcut: "", danger: false, check: false },
                       { name: "切换主题", icon: "theme", shortcut: "", danger: false, check: false },
                       { name: "退出 WGR", icon: "close", shortcut: "", danger: true,  check: false } ]

            Item {
                width: parent.width
                height: 40
                Rectangle {
                    anchors.fill: parent
                    radius: WgrTheme.rControl
                    color: hover.hovered
                           ? (modelData.danger ? Qt.rgba(0.9, 0.28, 0.3, 0.12) : WgrTheme.t.hoverLayer)
                           : "transparent"
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                }
                WgrIcon {
                    id: ic
                    x: WgrTheme.md
                    anchors.verticalCenter: parent.verticalCenter
                    name: modelData.icon
                    color: modelData.danger ? WgrTheme.t.danger : WgrTheme.t.textDim
                }
                Text {
                    x: 48
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.name + (modelData.check ? "（已开启）" : "")
                    font.family: WgrTheme.fontFamily
                    font.pixelSize: 14
                    color: modelData.danger ? WgrTheme.t.danger : WgrTheme.t.text
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.itemClicked(modelData.name) }
            }
        }
    }
}
