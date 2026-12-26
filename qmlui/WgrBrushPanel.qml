import QtQuick

// WGR brush panel (UI-2): mode tiles with tactile selection, value-pill width
// slider and a recessed liquid-glass stroke preview tray.
WgrGlassPanel {
    id: root

    property real brushWidth: 4.0
    property color brushColor: "#FF3B30"
    property int brushMode: 0     // 0 pen 1 highlighter 2 arrow
    signal modeSelected(int mode)
    // 用户拖动/点击滑块后的线宽变更：向上转发给 bridge，由 bridge 回流刷新
    // brushWidth（避免直接给 brushWidth 赋值破坏与 bridge 的属性绑定）
    signal widthEdited(real width)

    width: 300
    height: 196
    radius: WgrTheme.rPanel

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - WgrTheme.md * 2
        spacing: WgrTheme.sm

        Row {
            width: parent.width
            height: 16
            spacing: WgrTheme.sm
            Rectangle {
                width: 3; height: 12; radius: 1.5
                color: WgrTheme.t.accent
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                id: brushTitle
                text: "笔刷"
                font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
            }
            Item {
                width: Math.max(0, parent.width - 3 - brushTitle.implicitWidth
                                   - previewHint.implicitWidth - WgrTheme.sm * 3)
                height: 1
            }
            Text {
                id: previewHint
                text: "实时预览"
                font { family: WgrTheme.fontFamily; pixelSize: 10 }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        Item {
            width: parent.width
            height: 48

            Row {
                anchors.centerIn: parent
                spacing: WgrTheme.sm
                Repeater {
                    model: [{ name: "画笔", icon: "pen" },
                            { name: "荧光笔", icon: "highlighter" },
                            { name: "箭头", icon: "cursor" }]

                    Item {
                        readonly property bool activeMode: root.brushMode === index
                        width: 84; height: 48
                        scale: press.pressed ? 0.96 : 1.0
                        Behavior on scale { NumberAnimation { duration: WgrTheme.durPress; easing.type: Easing.OutCubic } }

                    Rectangle {
                        anchors.fill: parent
                        radius: WgrTheme.rControl
                        color: activeMode ? WgrTheme.t.accentSoft
                                          : (hover.hovered ? WgrTheme.t.rowHover : WgrTheme.t.surfaceInset)
                        border.width: 1
                        border.color: activeMode ? WgrTheme.t.accentBorder
                                                 : (hover.hovered ? WgrTheme.t.glassRimSide : WgrTheme.t.groupBorder)
                        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                        Behavior on border.color { ColorAnimation { duration: WgrTheme.durHover } }
                        Rectangle {   // inner top glare
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: Math.max(0, parent.radius - 1)
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, activeMode ? 0.16 : (WgrTheme.dark ? 0.08 : 0.34)) }
                                GradientStop { position: 0.55; color: Qt.rgba(1, 1, 1, 0) }
                            }
                        }
                    }
                    Column {
                        anchors.centerIn: parent
                        spacing: 1
                        WgrIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            name: modelData.icon
                            active: activeMode
                            color: activeMode ? WgrTheme.t.accentInk : WgrTheme.t.textDim
                            width: 20; height: 20
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData.name
                            font {
                                family: WgrTheme.fontFamily
                                pixelSize: 11
                                weight: activeMode ? Font.DemiBold : Font.Normal
                            }
                            color: activeMode ? WgrTheme.t.accentInk : WgrTheme.t.textDim
                        }
                    }
                    // active corner pip
                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.rightMargin: WgrTheme.sm; anchors.topMargin: WgrTheme.sm
                        width: 6; height: 6; radius: 3
                        color: WgrTheme.t.accent
                        opacity: activeMode ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { id: press; onTapped: root.modeSelected(index) }
                }
            }
        }
        }

        Rectangle {
            width: parent.width
            height: 1
            color: WgrTheme.t.groupBorder
            opacity: 0.8
        }

        Row {
            width: parent.width
            height: 24
            spacing: WgrTheme.md

            Text {
                text: "线宽"
                font { family: WgrTheme.fontFamily; pixelSize: 12 }
                color: WgrTheme.t.textDim
                anchors.verticalCenter: parent.verticalCenter
                width: 40
            }
            WgrSlider {
                id: widthSlider
                width: 140
                from: 1; to: 60
                value: root.brushWidth
                onValueChanged: {
                    const w = Math.round(value * 10) / 10
                    if (Math.abs(w - root.brushWidth) > 0.001)
                        root.widthEdited(w)
                }
                anchors.verticalCenter: parent.verticalCenter
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 64; height: 24; radius: WgrTheme.rPill
                color: WgrTheme.t.surfaceInset
                border.width: 1
                border.color: WgrTheme.t.groupBorder
                Text {
                    anchors.centerIn: parent
                    text: widthSlider.value.toFixed(1) + " px"
                    font { family: WgrTheme.monoFamily; pixelSize: 11; weight: Font.DemiBold }
                    color: WgrTheme.t.text
                }
            }
        }

        // recessed preview tray with live sine stroke
        Rectangle {
            width: parent.width
            height: 44
            radius: WgrTheme.rControl
            color: WgrTheme.t.surfaceInset
            border.width: 1
            border.color: WgrTheme.t.groupBorder

            Canvas {
                id: preview
                anchors.centerIn: parent
                width: parent.width - 12
                height: parent.height - 4
                onPaint: {
                    const ctx = getContext("2d");
                    ctx.clearRect(0, 0, width, height);
                    ctx.globalAlpha = 1.0;
                    // subtle baseline guide
                    ctx.strokeStyle = Qt.rgba(WgrTheme.t.stroke.r, WgrTheme.t.stroke.g,
                                              WgrTheme.t.stroke.b, WgrTheme.dark ? 0.45 : 0.7);
                    ctx.lineWidth = 1;
                    ctx.setLineDash([3, 5]);
                    ctx.beginPath();
                    ctx.moveTo(8, height / 2);
                    ctx.lineTo(width - 8, height / 2);
                    ctx.stroke();
                    ctx.setLineDash([]);
                    // brush stroke — UI-5: compress preview thickness into the 40px
                    // tray (up to 60px real width would otherwise clip top/bottom)
                    const rawW = root.brushMode === 1
                            ? Math.min(60, Math.max(14, root.brushWidth * 1.6))
                            : Math.max(1, root.brushWidth);
                    const previewW = Math.max(1.5, Math.min(30, 1.2 + rawW * 0.44));
                    const previewAmp = Math.max(1.2, Math.min(8, (height - previewW) / 2 - 3));
                    ctx.strokeStyle = root.brushColor;
                    ctx.globalAlpha = root.brushMode === 1 ? 0.4 : 1.0;
                    ctx.lineWidth = previewW;
                    ctx.lineCap = "round";
                    ctx.lineJoin = "round";
                    ctx.beginPath();
                    for (let x = 8; x <= width - 8; x += 2) {
                        const y = height / 2 + Math.sin(x * 0.045) * previewAmp;
                        if (x === 8) ctx.moveTo(x, y); else ctx.lineTo(x, y);
                    }
                    ctx.stroke();
                }
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                Connections {
                    target: root
                    function onBrushWidthChanged() { preview.requestPaint(); }
                    function onBrushColorChanged() { preview.requestPaint(); }
                    function onBrushModeChanged() { preview.requestPaint(); }
                }
                Connections {
                    target: WgrTheme
                    function onDarkChanged() { preview.requestPaint(); }
                }
                Component.onCompleted: requestPaint()
            }
        }
    }
}