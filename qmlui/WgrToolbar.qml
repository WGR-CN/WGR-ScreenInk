import QtQuick

// WGR modern toolbar (UI-2): liquid-glass pill with four tactile grouped
// capsules: tools / history / styles / dismiss. All controls keep 40x40 touch
// targets while their visual surfaces float on a lighter 34x34 layer.
WgrGlassPanel {
    id: root

    property int currentTool: 0        // 0 pen 1 highlighter 2 cursor 3 eraser
    property bool canUndo: true
    property bool canRedo: false
    property bool slideshow: false     // 放映模式：收起按钮同位替换为"退出放映"
    property string openPopup: ""      // "" | color | brush | menu（弹层触发按钮同步显示激活态）
    signal toolRequested(int tool)
    signal colorRequested()
    signal brushRequested()
    signal menuRequested()
    signal undoRequested()
    signal redoRequested()
    signal clearRequested()
    signal collapseRequested()
    signal exitShowRequested()

    height: 56
    radius: WgrTheme.rBar

    component GroupCapsule: Item {
        id: capsule
        property alias spacing: row.spacing
        default property alias content: row.data
        height: 44
        width: row.width + 8

        Rectangle {
            anchors.fill: parent
            radius: WgrTheme.rPanel
            color: WgrTheme.t.groupFill
            border.width: 1
            border.color: WgrTheme.t.groupBorder
            opacity: 0.9
        }
        Rectangle {   // subtle top edge sheen on each capsule
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.leftMargin: 10; anchors.rightMargin: 10; anchors.topMargin: 1
            height: 1
            color: WgrTheme.t.glassRimSide
            opacity: 0.45
        }
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 2
        }
    }

    Row {
        anchors.centerIn: parent
        spacing: WgrTheme.sm

        // ---- 1. annotation tools（固定顺序：鼠标 → 圆笔 → 荧光笔 → 橡皮） ----
        GroupCapsule {
            WgrToolButton {
                objectName: "toolCursor"
                icon: "cursor"; tip: "鼠标"; checked: root.currentTool === 2
                onClicked: root.toolRequested(2)
            }
            WgrToolButton {
                objectName: "toolPen"
                icon: "pen"; tip: "画笔"; checked: root.currentTool === 0
                onClicked: root.toolRequested(0)
            }
            WgrToolButton {
                objectName: "toolHighlighter"
                icon: "highlighter"; tip: "荧光笔"; checked: root.currentTool === 1
                onClicked: root.toolRequested(1)
            }
            WgrToolButton {
                objectName: "toolEraser"
                icon: "eraser"; tip: "橡皮"; checked: root.currentTool === 3
                onClicked: root.toolRequested(3)
            }
        }

        // ---- 2. history & clear ----
        GroupCapsule {
            WgrToolButton {
                icon: "undo"; checked: false
                enabled: root.canUndo
                onClicked: root.undoRequested()
            }
            WgrToolButton {
                icon: "redo"; checked: false
                enabled: root.canRedo
                onClicked: root.redoRequested()
            }
            WgrToolButton {
                icon: "clear"; danger: true
                onClicked: root.clearRequested()
            }
        }

        // ---- 3. color / brush / menu ----
        GroupCapsule {
            WgrToolButton {
                icon: "palette"; tip: "批注颜色"
                checked: root.openPopup === "color"
                onClicked: root.colorRequested()
            }
            WgrToolButton {
                icon: "settings"; tip: "笔刷设置"
                checked: root.openPopup === "brush"
                onClicked: root.brushRequested()
            }
            WgrToolButton {
                icon: "dots"; tip: "更多功能"
                checked: root.openPopup === "menu" || root.openPopup === "settings"
                onClicked: root.menuRequested()
            }
        }

        // ---- 4. dismiss / exit slideshow ----
        GroupCapsule {
            WgrToolButton {
                icon: "close"; tip: "收起工具栏"
                visible: !root.slideshow
                onClicked: root.collapseRequested()
            }
            Item {
                width: 96; height: 36
                visible: root.slideshow
                Rectangle {
                    id: exitSurface
                    anchors.fill: parent
                    radius: WgrTheme.rPanel
                    color: exitPress.pressed ? Qt.rgba(WgrTheme.t.danger.r, WgrTheme.t.danger.g,
                                                       WgrTheme.t.danger.b, 0.24)
                                             : (exitHover.hovered
                                                ? Qt.rgba(WgrTheme.t.danger.r, WgrTheme.t.danger.g,
                                                          WgrTheme.t.danger.b, 0.20)
                                                : Qt.rgba(WgrTheme.t.danger.r, WgrTheme.t.danger.g,
                                                          WgrTheme.t.danger.b, 0.13))
                    border.width: 1
                    border.color: WgrTheme.t.dangerBorder
                    scale: exitPress.pressed ? 0.96 : 1.0
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                    Behavior on scale { NumberAnimation { duration: WgrTheme.durPress } }
                    Rectangle {
                        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                        anchors.leftMargin: 12; anchors.rightMargin: 12; anchors.topMargin: 1
                        height: 1
                        color: Qt.rgba(1, 1, 1, WgrTheme.dark ? 0.14 : 0.45)
                        opacity: 0.8
                    }
                }
                Text {
                    anchors.centerIn: parent
                    text: "退出放映"
                    font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                    color: WgrTheme.t.danger
                }
                HoverHandler { id: exitHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { id: exitPress; onTapped: root.exitShowRequested() }
            }
        }
    }
}