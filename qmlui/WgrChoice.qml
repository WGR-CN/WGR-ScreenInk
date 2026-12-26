import QtQuick

// WGR choice (Settings-2): pill segmented control for small closed option sets.
// The value is owned by the host/bridge: clicking emits chosen(index) and the
// parent binding updates currentIndex after the host confirms persistence.
Item {
    id: root

    property var options: []
    property int currentIndex: 0
    readonly property string currentText: (currentIndex >= 0 && currentIndex < options.length)
                                           ? String(options[currentIndex]) : ""
    signal chosen(int index)

    width: row.width
    height: 28

    Row {
        id: row
        spacing: WgrTheme.xs

        Repeater {
            model: root.options

            Item {
                id: option
                readonly property bool selected: root.currentIndex === index
                objectName: "choiceOption"
                property string optionText: String(modelData)
                width: Math.max(52, label.implicitWidth + 20)
                height: 28
                scale: press.pressed ? 0.96 : 1.0
                Behavior on scale {
                    NumberAnimation {
                        duration: press.pressed ? WgrTheme.durPress : WgrTheme.durHover
                        easing.type: Easing.OutCubic
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    radius: WgrTheme.rPill
                    color: option.selected ? WgrTheme.t.accentSoft
                                           : (hover.hovered ? WgrTheme.t.rowHover
                                                            : WgrTheme.t.surfaceInset)
                    border.width: 1
                    border.color: option.selected ? WgrTheme.t.accentBorder
                                                  : (hover.hovered ? WgrTheme.t.glassOutlineStrong
                                                                   : WgrTheme.t.groupBorder)
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                    Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }

                    Rectangle {
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
                        height: parent.height * 0.44
                        radius: WgrTheme.rPill
                        opacity: option.selected ? 0.42 : 0.20
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: WgrTheme.t.glassSheenTop }
                            GradientStop { position: 1.0; color: "transparent" }
                        }
                    }
                }

                Text {
                    id: label
                    anchors.centerIn: parent
                    text: option.optionText
                    font {
                        family: WgrTheme.fontFamily
                        pixelSize: 11
                        weight: option.selected ? Font.DemiBold : Font.Normal
                    }
                    color: option.selected ? WgrTheme.t.accentInk : WgrTheme.t.textDim
                    Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                }

                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler { id: press; onTapped: root.chosen(index) }
            }
        }
    }
}