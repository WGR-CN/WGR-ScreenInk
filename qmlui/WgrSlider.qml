import QtQuick

// WGR slider (UI-2): frosted 6px track, teal fill, 18px glass knob with halo
// and inner accent core. Hit geometry and value math stay touch-friendly.
Item {
    id: root

    property real from: 0
    property real to: 100
    property real value: from
    onValueChanged: handleX = Qt.binding(function () {
        const f = (root.value - root.from) / Math.max(1e-6, root.to - root.from);
        return f * (track.width - 18);
    })
    property real handleX: 0

    width: 220; height: 24

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        x: 0; width: parent.width
        height: 6; radius: 3
        color: WgrTheme.t.surfaceInset
        border.width: 1
        border.color: WgrTheme.t.stroke
        opacity: 0.95

        // filled portion with a soft top highlight
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: handleX + 9
            height: 6; radius: 3
            color: WgrTheme.t.accent
            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.leftMargin: 3; anchors.rightMargin: 3; anchors.topMargin: 1
                height: 1; radius: 0.5
                color: Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.35 : 0.45)
                opacity: 0.8
            }
        }

        Rectangle {   // hover / drag halo (behind the knob so the core stays crisp)
            x: handleX - 5
            y: (track.height - height) / 2
            width: 28; height: 28; radius: 14
            color: WgrTheme.t.accentHalo
            opacity: drag.active || hover.hovered ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
        }

        Rectangle {   // handle
            id: handle
            x: handleX
            y: (track.height - height) / 2
            width: 18; height: 18; radius: 9
            color: WgrTheme.t.surface
            border.color: WgrTheme.t.accent
            border.width: 2
            scale: drag.active ? 1.10 : (hover.hovered ? 1.06 : 1.0)
            Behavior on scale { NumberAnimation { duration: WgrTheme.durHover; easing.type: Easing.OutCubic } }

            // inner accent core
            Rectangle {
                anchors.centerIn: parent
                width: 6; height: 6; radius: 3
                color: WgrTheme.t.accent
                opacity: drag.active ? 1.0 : 0.85
            }
        }
    }

    property real _dragStartX: 0
    DragHandler {
        id: drag
        target: null
        xAxis.enabled: true
        onActiveChanged: {
            if (active) root._dragStartX = handleX
            else root.value = computedValue()
        }
        onActiveTranslationChanged: {
            if (!active) return
            handleX = Math.max(0, Math.min(track.width - 18, root._dragStartX + activeTranslation.x))
            root.value = computedValue()
        }
    }
    TapHandler {
        onTapped: (eventPoint) => {
            const localX = eventPoint.position.x
            handleX = Math.max(0, Math.min(track.width - 18, localX - 9))
            root.value = computedValue()
        }
    }

    function computedValue() {
        const f = handleX / Math.max(1, track.width - 18);
        return root.from + f * (root.to - root.from);
    }
}