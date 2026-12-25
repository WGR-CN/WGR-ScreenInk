import QtQuick

// WGR icon button on glass: hover layer, press scale, selection indicator bar.
Item {
    id: root

    property string icon: ""
    property string tip: ""
    property bool checked: false
    property color iconColor: checked ? WgrTheme.t.accent : WgrTheme.t.textDim
    signal clicked()

    width: 40; height: 40

    // hover layer
    Rectangle {
        anchors.fill: parent
        radius: WgrTheme.rControl
        color: WgrTheme.t.hoverLayer
        opacity: hover.hovered && !pressed.pressed ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
    }

    // selection indicator (left vertical bar, slides in)
    Rectangle {
        id: indicator
        x: 2
        width: 3
        radius: 1.5
        y: parent.height / 2 - 10
        height: 20
        color: WgrTheme.t.accent
        opacity: root.checked ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
        Behavior on y {
            NumberAnimation {
                duration: WgrTheme.durIndicator
                easing.type: Easing.OutBack; easing.overshoot: 0.8
            }
        }
    }

    WgrIcon {
        id: glyph
        anchors.centerIn: parent
        name: root.icon
        color: root.iconColor
        active: root.checked
        scale: pressed.pressed ? 0.9 : (hover.hovered ? 1.06 : 1.0)
        Behavior on scale {
            NumberAnimation {
                duration: pressed.pressed ? WgrTheme.durPress : WgrTheme.durHover
                easing.type: Easing.OutCubic
            }
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: pressed; onTapped: root.clicked() }
}
