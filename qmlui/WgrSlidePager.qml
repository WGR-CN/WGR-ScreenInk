import QtQuick

// WGR 放映侧边翻页条（UI-5）：与批注栏同款 WgrGlassPanel 液态玻璃材质。
// 仅负责视觉；鼠标热区由宿主 QmlToolbar::SlidePager 处理，避免 QML 小窗抢占焦点。
// 上 1/3 上一页、中间 当前页数/总页数、下 1/3 下一页；中间不参与翻页。
WgrGlassPanel {
    id: root
    objectName: "wgrSlidePager"

    property bool darkMode: true
    property string pageText: "–"
    property int hoverZone: 0      // -1 上一页，0 中间/无，1 下一页
    property int pressedZone: 0
    readonly property bool liquidGlass: true

    width: 54
    height: 168
    radius: WgrTheme.rPanel
    shadowEnabled: false
    liveBackdrop: false

    onDarkModeChanged: WgrTheme.dark = darkMode
    Component.onCompleted: WgrTheme.dark = darkMode

    // 与批注栏 WgrToolbar.GroupCapsule 同款的内嵌胶囊底板
    Rectangle {
        anchors.fill: parent
        anchors.margins: 4
        radius: 11
        color: WgrTheme.t.groupFill
        border.width: 1
        border.color: WgrTheme.t.groupBorder
        opacity: 0.9
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 5
        height: 1
        color: WgrTheme.t.glassRimSide
        opacity: 0.45
    }

    // 上 1/3：上一页
    Rectangle {
        id: upSurface
        x: 6; y: 7
        width: 42; height: 42
        radius: 9
        readonly property bool hovered: root.hoverZone === -1
        readonly property bool pressed: root.pressedZone === -1
        color: pressed ? WgrTheme.t.rowPress
                       : (hovered ? WgrTheme.t.rowHover : "transparent")
        border.width: (hovered || pressed) ? 1 : 0
        border.color: pressed ? WgrTheme.t.accentBorder : WgrTheme.t.glassRimSide
        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
        Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }

        WgrIcon {
            anchors.centerIn: parent
            width: 22; height: 22
            name: "chevronUp"
            strokeWidth: 1.8
            active: upSurface.pressed
            color: (upSurface.hovered || upSurface.pressed)
                   ? WgrTheme.t.accent : WgrTheme.t.textDim
            scale: upSurface.pressed ? 0.9 : (upSurface.hovered ? 1.04 : 1.0)
            Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
            Behavior on scale {
                NumberAnimation {
                    duration: upSurface.pressed ? WgrTheme.durPress : WgrTheme.durHover
                    easing.type: Easing.OutCubic
                }
            }
        }
    }

    // 中 1/3：当前页数/总页数（不响应翻页）
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 56
        width: 46
        height: 56
        text: root.pageText
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 9
        font {
            family: WgrTheme.fontFamily
            pixelSize: 13
            weight: Font.DemiBold
        }
        color: WgrTheme.t.text
    }

    Rectangle {
        x: 12; y: 56
        width: parent.width - 24; height: 1
        color: WgrTheme.t.rowDivider
        opacity: 0.8
    }
    Rectangle {
        x: 12; y: 112
        width: parent.width - 24; height: 1
        color: WgrTheme.t.rowDivider
        opacity: 0.8
    }

    // 下 1/3：下一页
    Rectangle {
        id: downSurface
        x: 6; y: 119
        width: 42; height: 42
        radius: 9
        readonly property bool hovered: root.hoverZone === 1
        readonly property bool pressed: root.pressedZone === 1
        color: pressed ? WgrTheme.t.rowPress
                       : (hovered ? WgrTheme.t.rowHover : "transparent")
        border.width: (hovered || pressed) ? 1 : 0
        border.color: pressed ? WgrTheme.t.accentBorder : WgrTheme.t.glassRimSide
        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
        Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }

        WgrIcon {
            anchors.centerIn: parent
            width: 22; height: 22
            name: "chevronDown"
            strokeWidth: 1.8
            active: downSurface.pressed
            color: (downSurface.hovered || downSurface.pressed)
                   ? WgrTheme.t.accent : WgrTheme.t.textDim
            scale: downSurface.pressed ? 0.9 : (downSurface.hovered ? 1.04 : 1.0)
            Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
            Behavior on scale {
                NumberAnimation {
                    duration: downSurface.pressed ? WgrTheme.durPress : WgrTheme.durHover
                    easing.type: Easing.OutCubic
                }
            }
        }
    }
}