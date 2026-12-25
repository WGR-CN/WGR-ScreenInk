import QtQuick

// WGR modern toolbar: pill glass bar, sliding selection indicator,
// popovers for color / brush / settings / overflow menu.
WgrGlassPanel {
    id: root

    property int currentTool: 0        // 0 pen 1 highlighter 2 cursor 3 eraser
    property bool canUndo: true
    property bool canRedo: false
    signal toolRequested(int tool)
    signal colorRequested()
    signal brushRequested()
    signal menuRequested()
    signal undoRequested()
    signal redoRequested()
    signal clearRequested()

    height: 56
    radius: WgrTheme.rPill

    Row {
        anchors.verticalCenter: parent.verticalCenter
        x: (parent.width - width) / 2
        spacing: 2

        WgrToolButton {
            icon: "pen"; tip: "画笔"; checked: root.currentTool === 0
            onClicked: root.toolRequested(0)
        }
        WgrToolButton {
            icon: "highlighter"; tip: "荧光笔"; checked: root.currentTool === 1
            onClicked: root.toolRequested(1)
        }
        WgrToolButton {
            icon: "cursor"; tip: "箭头"; checked: root.currentTool === 2
            onClicked: root.toolRequested(2)
        }
        WgrToolButton {
            icon: "eraser"; tip: "橡皮"; checked: root.currentTool === 3
            onClicked: root.toolRequested(3)
        }

        Item { width: WgrTheme.sm; height: 1 }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 1; height: 24
            color: WgrTheme.t.stroke
            opacity: 0.8
        }

        Item { width: WgrTheme.sm; height: 1 }

        WgrToolButton {
            icon: "undo"; checked: false
            enabled: root.canUndo
            iconColor: enabled ? WgrTheme.t.textDim : Qt.rgba(WgrTheme.t.textDim.r, WgrTheme.t.textDim.g, WgrTheme.t.textDim.b, 0.35)
            onClicked: root.undoRequested()
        }
        WgrToolButton {
            icon: "redo"; checked: false
            enabled: root.canRedo
            iconColor: enabled ? WgrTheme.t.textDim : Qt.rgba(WgrTheme.t.textDim.r, WgrTheme.t.textDim.g, WgrTheme.t.textDim.b, 0.35)
            onClicked: root.redoRequested()
        }
        WgrToolButton {
            icon: "clear"
            iconColor: WgrTheme.t.danger
            onClicked: root.clearRequested()
        }

        Item { width: WgrTheme.sm; height: 1 }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 1; height: 24
            color: WgrTheme.t.stroke
            opacity: 0.8
        }

        Item { width: WgrTheme.sm; height: 1 }

        WgrToolButton { icon: "palette"; tip: "批注颜色"; onClicked: root.colorRequested() }
        WgrToolButton { icon: "settings"; tip: "笔刷设置"; onClicked: root.brushRequested() }
        WgrToolButton { icon: "dots"; tip: "更多功能"; onClicked: root.menuRequested() }
    }
}
