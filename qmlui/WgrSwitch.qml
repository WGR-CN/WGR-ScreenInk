import QtQuick

// WGR switch (UI-2): 39x24 glass track + luminous thumb, hover halo.
// Size contract 39x24 is relied on by the automated QA harness.
Item {
    id: root

    property bool checked: false
    signal toggled()

    width: 39; height: 24
    opacity: enabled ? 1.0 : 0.45
    scale: tap.pressed ? 0.96 : 1.0
    Behavior on scale {
        NumberAnimation {
            duration: tap.pressed ? WgrTheme.durPress : WgrTheme.durHover
            easing.type: Easing.OutCubic
        }
    }

    Rectangle {
        id: halo
        anchors.fill: parent
        anchors.margins: -3
        radius: WgrTheme.rPill
        color: WgrTheme.t.accentHalo
        opacity: hover.hovered && !tap.pressed ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
    }

    Rectangle {
        id: track
        anchors.fill: parent
        radius: WgrTheme.rPill
        color: root.checked ? WgrTheme.t.accent : WgrTheme.t.surfaceInset
        border.width: 1
        border.color: root.checked ? Qt.rgba(1, 1, 1, 0.20)
                                   : (hover.hovered ? WgrTheme.t.accentBorder : WgrTheme.t.glassOutlineStrong)
        Behavior on color { ColorAnimation { duration: WgrTheme.durGlass } }
        Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }

        // top sheen inside the track
        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: parent.height * 0.46
            radius: WgrTheme.rPill
            gradient: Gradient {
                GradientStop { position: 0.0; color: WgrTheme.t.glassSheenTop }
                GradientStop { position: 1.0; color: "transparent" }
            }
            opacity: root.checked ? 0.50 : 0.28
        }
    }

    // soft drop under the thumb
    Rectangle {
        x: root.checked ? track.width - width - 3 : 3
        y: 4
        width: 18; height: 18; radius: 9
        color: Qt.rgba(0, 0, 0, WgrTheme.dark ? 0.35 : 0.16)
        Behavior on x {
            NumberAnimation {
                duration: WgrTheme.durIndicator
                easing.type: Easing.OutBack; easing.overshoot: 0.9
            }
        }
    }

    Rectangle {
        id: thumb
        x: root.checked ? track.width - width - 3 : 3
        anchors.verticalCenter: parent.verticalCenter
        width: 18; height: 18; radius: 9
        color: WgrTheme.dark ? (root.checked ? "#F6FBFA" : "#DDE3EA") : "#FFFFFF"
        border.width: 1
        border.color: root.checked ? Qt.rgba(1, 1, 1, 0.62) : WgrTheme.t.glassOutline
        Behavior on x {
            NumberAnimation {
                duration: WgrTheme.durIndicator
                easing.type: Easing.OutBack; easing.overshoot: 0.9
            }
        }
        Behavior on color { ColorAnimation { duration: WgrTheme.durGlass } }
    }

    HoverHandler { id: hover; enabled: root.enabled; cursorShape: Qt.PointingHandCursor }
    // 状态由宿主/父级绑定驱动：点击只发出请求，避免内部赋值打断外部属性绑定
    TapHandler { id: tap; enabled: root.enabled; onTapped: root.toggled() }
}