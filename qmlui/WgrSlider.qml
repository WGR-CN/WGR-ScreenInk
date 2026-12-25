import QtQuick

// WGR slider: 4px rounded track, accent fill, 18px handle with hover halo.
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

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        x: 0; width: parent.width
        height: 4; radius: 2
        color: WgrTheme.t.stroke

        Rectangle {
            width: handleX + 9
            height: 4; radius: 2
            color: WgrTheme.t.accent
        }

        Rectangle {   // handle
            id: handle
            x: handleX
            y: -7
            width: 18; height: 18; radius: 9
            color: WgrTheme.t.surface
            border.color: WgrTheme.t.accent
            border.width: 2

            Rectangle {   // hover halo
                anchors.centerIn: parent
                width: 28; height: 28; radius: 14
                color: WgrTheme.t.accentSoft
                opacity: drag.active || hover.hovered ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
            }
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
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
