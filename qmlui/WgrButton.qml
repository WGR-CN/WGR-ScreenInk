import QtQuick

// WGR button (Settings-2): compact Fluent pill button with hover/press feedback.
Item {
    id: root

    property string text: ""
    property bool primary: false
    property bool danger: false
    property bool interactive: true
    readonly property bool hovered: root.interactive && hover.hovered
    readonly property bool pressed: root.interactive && press.pressed
    signal clicked()

    width: Math.max(72, label.implicitWidth + 24)
    height: 28
    opacity: interactive ? 1.0 : 0.45
    scale: press.pressed && interactive ? 0.96 : 1.0
    Behavior on scale {
        NumberAnimation {
            duration: press.pressed ? WgrTheme.durPress : WgrTheme.durHover
            easing.type: Easing.OutCubic
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: WgrTheme.rControl
        color: root.danger
               ? (root.pressed ? Qt.rgba(WgrTheme.t.danger.r, WgrTheme.t.danger.g, WgrTheme.t.danger.b, 0.28)
                               : (root.hovered ? Qt.rgba(WgrTheme.t.danger.r, WgrTheme.t.danger.g, WgrTheme.t.danger.b, 0.20)
                                               : WgrTheme.t.dangerSoft))
               : (root.primary
                  ? (root.pressed ? WgrTheme.t.rowPress
                                  : (root.hovered ? WgrTheme.t.accentHalo : WgrTheme.t.accentSoft))
                  : (root.pressed ? WgrTheme.t.rowPress
                                  : (root.hovered ? WgrTheme.t.rowHover : WgrTheme.t.surfaceInset)))
        border.width: 1
        border.color: root.danger
                      ? WgrTheme.t.dangerBorder
                      : (root.primary ? WgrTheme.t.accentBorder
                                      : (root.hovered ? WgrTheme.t.glassOutlineStrong
                                                      : WgrTheme.t.groupBorder))
        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
        Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }

        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: parent.height * 0.44
            radius: WgrTheme.rControl
            opacity: root.primary ? 0.34 : 0.16
            gradient: Gradient {
                GradientStop { position: 0.0; color: WgrTheme.t.glassSheenTop }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
    }

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        font {
            family: WgrTheme.fontFamily
            pixelSize: 11
            weight: root.primary || root.danger ? Font.DemiBold : Font.Normal
        }
        color: root.danger ? WgrTheme.t.danger
                           : (root.primary ? WgrTheme.t.accentInk : WgrTheme.t.text)
    }

    HoverHandler { id: hover; enabled: root.interactive; cursorShape: Qt.PointingHandCursor }
    TapHandler {
        id: press
        enabled: root.interactive
        onTapped: root.clicked()
    }
}