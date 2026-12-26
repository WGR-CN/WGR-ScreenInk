import QtQuick

// WGR setting row (Settings-2): title + truncated description on the left,
// either a real control (assigned via `control:`) or a non-interactive status
// badge on the right. Rows without control never pretend to be interactive.
Item {
    id: root

    property string title: ""
    property string description: ""
    property string badge: ""       // non-empty = read-only status badge (说明/固定/未实现/...)
    property bool badgeAccent: false
    property bool showDivider: false
    property Item control: null

    width: parent ? parent.width : 400
    height: Math.max(42, controlSlot.height + 14)

    Component.onCompleted: attachControl()

    function attachControl() {
        if (!root.control) return
        root.control.parent = controlSlot
        root.control.x = 0
        root.control.y = 0
    }

    readonly property int rightReserve: control ? (controlSlot.width + 16)
                                                : (badgeBox.width + 16)

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 1
        color: WgrTheme.t.rowDivider
        visible: root.showDivider
    }

    Column {
        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        width: Math.max(40, root.width - root.rightReserve)
        spacing: 2

        Text {
            width: parent.width
            text: root.title
            font { family: WgrTheme.fontFamily; pixelSize: 12 }
            color: WgrTheme.t.text
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: root.description
            font { family: WgrTheme.fontFamily; pixelSize: 11 }
            color: WgrTheme.t.textDim
            elide: Text.ElideRight
            visible: root.description.length > 0
        }
    }

    Item {
        id: controlSlot
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: childrenRect.width
        height: childrenRect.height
        visible: root.control !== null
    }

    Rectangle {
        id: badgeBox
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        visible: root.control === null && root.badge.length > 0
        width: badgeText.implicitWidth + 16
        height: 22
        radius: WgrTheme.rPill
        color: root.badgeAccent ? WgrTheme.t.accentSoft : WgrTheme.t.badgeFill
        border.width: 1
        border.color: root.badgeAccent ? WgrTheme.t.accentBorder : WgrTheme.t.badgeBorder

        Text {
            id: badgeText
            anchors.centerIn: parent
            text: root.badge
            font { family: WgrTheme.fontFamily; pixelSize: 10 }
            color: root.badgeAccent ? WgrTheme.t.accentInk : WgrTheme.t.textDim
        }
    }
}