import QtQuick

// WGR icon button (UI-2): 40x40 touch target, 34x34 liquid-glass surface,
// hover lift, press compression and a glowing accent indicator under the
// selected tool.
Item {
    id: root

    property string icon: ""
    property string tip: ""
    property bool checked: false
    property bool danger: false
    property color iconColor: checked ? WgrTheme.t.accentInk
                                      : (danger ? WgrTheme.t.danger : WgrTheme.t.textDim)
    signal clicked()

    width: 40; height: 40
    opacity: enabled ? 1.0 : 0.55

    HoverHandler {
        id: hover
        enabled: root.enabled
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    // tactile glass surface (34x34 centred inside the 40x40 hit target)
    Rectangle {
        id: surface
        anchors.centerIn: parent
        width: 34; height: 34
        radius: WgrTheme.rControl
        readonly property bool hovered: root.enabled && hover.hovered
        readonly property bool pressed: root.enabled && press.pressed
        color: root.checked && root.enabled
               ? WgrTheme.t.accentSoft
               : (root.danger && (pressed || hovered)
                  ? WgrTheme.t.dangerSoft
                  : (pressed ? WgrTheme.t.rowPress
                             : (hovered ? WgrTheme.t.rowHover : "transparent")))
        border.width: (root.checked || hovered) && root.enabled ? 1 : 0
        border.color: root.checked
                      ? (root.danger ? WgrTheme.t.dangerBorder : WgrTheme.t.accentBorder)
                      : (root.danger ? WgrTheme.t.dangerBorder : WgrTheme.t.glassRimSide)
        opacity: root.enabled && (root.checked || hovered || pressed) ? 1 : 0
        scale: pressed ? 0.93 : (hovered ? 1.03 : 1.0)

        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
        Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }
        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
        Behavior on scale {
            NumberAnimation {
                duration: press.pressed ? WgrTheme.durPress : WgrTheme.durHover
                easing.type: Easing.OutCubic
            }
        }

        // inner top highlight, gives the surface a lens-like liquid feel
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: Math.max(0, parent.radius - 1)
            visible: root.enabled && (root.checked || surface.hovered)
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.16 : 0.50) }
                GradientStop { position: 0.55; color: Qt.rgba(1, 1, 1, 0) }
            }
            opacity: root.checked ? 1.0 : 0.7
        }
    }

    WgrIcon {
        id: glyph
        anchors.centerIn: parent
        name: root.icon
        color: !root.enabled ? Qt.rgba(root.iconColor.r, root.iconColor.g,
                                       root.iconColor.b, 0.38)
                             : ((hover.hovered && !root.checked && !root.danger)
                                ? WgrTheme.t.text : root.iconColor)
        active: root.checked
        scale: root.enabled && press.pressed ? 0.9 : (root.enabled && hover.hovered ? 1.05 : 1.0)
        Behavior on scale {
            NumberAnimation {
                duration: press.pressed ? WgrTheme.durPress : WgrTheme.durHover
                easing.type: Easing.OutCubic
            }
        }
        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
    }

    // active tool indicator: floating accent pill at the bottom
    Rectangle {
        id: indicator
        anchors.horizontalCenter: parent.horizontalCenter
        y: 35
        width: root.checked ? 14 : 4
        height: 2.5
        radius: 1.25
        color: WgrTheme.t.accent
        opacity: root.checked ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: WgrTheme.durIndicator } }
        Behavior on width {
            NumberAnimation {
                duration: WgrTheme.durIndicator
                easing.type: Easing.OutCubic
            }
        }
        // soft glow under the indicator
        Rectangle {
            anchors.centerIn: parent
            width: parent.width + 8; height: 6
            radius: 3
            color: WgrTheme.t.accentHalo
            opacity: 0.55
        }
    }

    TapHandler { id: press; enabled: root.enabled; onTapped: root.clicked() }
}