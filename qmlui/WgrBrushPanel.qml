import QtQuick

// WGR brush panel: width slider with live stroke preview + brush modes.
WgrGlassPanel {
    id: root

    property real brushWidth: 4.0
    property color brushColor: "#FF3B30"
    property int brushMode: 0     // 0 pen 1 highlighter 2 arrow
    signal modeSelected(int mode)

    width: 300
    height: 196
    radius: WgrTheme.rPanel

    Column {
        anchors.fill: parent
        anchors.margins: WgrTheme.md
        spacing: WgrTheme.sm

        Text {
            text: "笔刷"
            font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
            color: WgrTheme.t.textDim
        }

        Row { spacing: WgrTheme.xs
            Repeater {
                model: [{ name: "画笔", icon: "pen" },
                        { name: "荧光笔", icon: "highlighter" },
                        { name: "箭头", icon: "cursor" }]

                Item {
                    width: 86; height: 48
                    Rectangle {
                        anchors.fill: parent
                        radius: WgrTheme.rControl
                        color: root.brushMode === index ? WgrTheme.t.accentSoft : (hover.hovered ? WgrTheme.t.hoverLayer : "transparent")
                        border.color: root.brushMode === index ? WgrTheme.t.accent : "transparent"
                        border.width: 1
                        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                    }
                    Column {
                        anchors.centerIn: parent
                        spacing: 2
                        WgrIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            name: modelData.icon
                            color: root.brushMode === index ? WgrTheme.t.accent : WgrTheme.t.textDim
                            active: root.brushMode === index
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData.name
                            font { family: WgrTheme.fontFamily; pixelSize: 11 }
                            color: root.brushMode === index ? WgrTheme.t.accent : WgrTheme.t.textDim
                        }
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.modeSelected(index) }
                }
            }
        }

        Item { width: 1; height: WgrTheme.xs }

        Row { spacing: WgrTheme.md
            Text {
                text: "线宽"
                font { family: WgrTheme.fontFamily; pixelSize: 12 }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
                width: 56
            }
            WgrSlider {
                id: widthSlider
                width: 140
                from: 1; to: 60
                value: root.brushWidth
                onValueChanged: root.brushWidth = Math.round(value * 10) / 10
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: widthSlider.value.toFixed(1) + " px"
                font { family: WgrTheme.monoFamily; pixelSize: 12 }
                color: WgrTheme.t.text
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        // live stroke preview: sine stroke at current width/color
        Canvas {
            id: preview
            width: parent.width - 8
            height: 40
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                ctx.strokeStyle = root.brushColor;
                ctx.globalAlpha = root.brushMode === 1 ? 0.4 : 1.0;
                ctx.lineWidth = root.brushMode === 1
                        ? Math.max(14, root.brushWidth * 1.6) : root.brushWidth;
                ctx.lineCap = "round";
                ctx.lineJoin = "round";
                ctx.beginPath();
                for (let x = 8; x <= width - 8; x += 2) {
                    const y = height / 2 + Math.sin(x * 0.045) * 10;
                    if (x === 8) ctx.moveTo(x, y); else ctx.lineTo(x, y);
                }
                ctx.stroke();
            }
            onWidthChanged: requestPaint()
            Connections {
                target: root
                function onBrushWidthChanged() { preview.requestPaint(); }
                function onBrushColorChanged() { preview.requestPaint(); }
                function onBrushModeChanged() { preview.requestPaint(); }
            }
            Component.onCompleted: requestPaint()
        }
    }
}
