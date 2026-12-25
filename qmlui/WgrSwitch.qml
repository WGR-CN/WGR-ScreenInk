import QtQuick

// WGR switch: 39x24 pill, thumb slides with spring-ish easing.
Item {
    id: root

    property bool checked: false
    signal toggled()

    width: 39; height: 24

    Rectangle {
        id: pill
        anchors.fill: parent
        radius: WgrTheme.rPill
        color: root.checked ? WgrTheme.t.accent : WgrTheme.t.stroke
        Behavior on color { ColorAnimation { duration: WgrTheme.durGlass } }

        Rectangle {
            id: thumb
            x: root.checked ? parent.width - width - 3 : 3
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18; radius: 9
            color: WgrTheme.t.surface
            Behavior on x {
                NumberAnimation {
                    duration: WgrTheme.durIndicator
                    easing.type: Easing.OutBack; easing.overshoot: 0.9
                }
            }
        }
    }

    HoverHandler { cursorShape: Qt.PointingHandCursor }
    // 状态由宿主/父级绑定驱动：点击只发出请求，避免内部赋值打断外部属性绑定
    TapHandler { onTapped: root.toggled() }
}
