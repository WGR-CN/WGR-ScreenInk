import QtQuick

// WGR settings center (Settings-2 / UI-5 unified): glass nav rail + page header
// + scrollable grouped cards + persistent footer. Layout contract: 640x420 panel
// inside the 656x508 settings window (preserved for UI-3/UI-4 automation).
WgrGlassPanel {
    id: root

    property int navIndex: 0
    // version stamp injected by the host scene (component stays bridge-free)
    property string versionText: "v1.1"
    property string buildLabel: "UI-5"
    property string buildChip: "UI-5 发行版"
    // UI-4：真实 GPU 液态玻璃是否已接管（由宿主场景注入；组件保持 bridge-free）
    property bool liveGlass: false
    readonly property string glassEffectDesc: root.liveGlass
        ? "实时 GPU 背景模糊（异常时自动回退伪玻璃）"
        : "自包含半透明玻璃材质，未启用系统实时背景模糊"
    width: 640
    height: 420
    radius: WgrTheme.rPanel

    readonly property var navItems: ["通用", "外观", "批注", "手势", "快捷键", "关于"]
    readonly property var navIcons: ["settings", "theme", "pen", "gesture", "keyboard", "info"]
    readonly property var pageTitles: ["常规偏好", "视觉风格", "批注默认值", "输入与触控", "快捷键", "关于与维护"]
    readonly property var pageHints: [
        "启动、窗口与退出行为",
        "主题、玻璃与设计规范",
        "默认工具、颜色、线宽与笔刷行为",
        "书写与防误触",
        "已实现的固定快捷键与可配置性审计",
        "版本、开源许可、诊断与恢复默认"
    ]

    // 每次重新打开设置中心回到通用页，避免残留上次页/确认状态
    Connections {
        target: bridge
        function onPopupChanged() {
            if (bridge.popupOpen === "settings") root.navIndex = 0
        }
    }

    // ---- left navigation rail ----
    Rectangle {
        id: rail
        x: WgrTheme.lg
        y: WgrTheme.lg
        width: 164
        height: parent.height - WgrTheme.lg * 2
        radius: WgrTheme.rPanel
        color: WgrTheme.t.settingsRail
        border.width: 1
        border.color: WgrTheme.t.glassOutline

        // soft top sheen
        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
            height: 64
            radius: parent.radius - 1
            gradient: Gradient {
                GradientStop { position: 0.0; color: WgrTheme.t.glassSheenTop }
                GradientStop { position: 1.0; color: "transparent" }
            }
            opacity: WgrTheme.dark ? 0.35 : 0.55
        }

        // brand mark
        Row {
            x: WgrTheme.md
            y: WgrTheme.md
            spacing: WgrTheme.sm

            Rectangle {
                width: 28; height: 28; radius: WgrTheme.rControl
                gradient: Gradient {
                    GradientStop { position: 0.0; color: WgrTheme.t.accent }
                    GradientStop { position: 1.0; color: WgrTheme.dark ? "#1AAFA5" : "#0B8079" }
                }
                Text {
                    anchors.centerIn: parent
                    text: "W"
                    font { family: WgrTheme.fontFamily; pixelSize: 14; weight: Font.Bold }
                    color: WgrTheme.t.accentText
                }
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Text {
                    text: "WGR"
                    font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                    color: WgrTheme.t.text
                }
                Text {
                    text: "设置中心"
                    font { family: WgrTheme.fontFamily; pixelSize: 10 }
                    color: WgrTheme.t.textDim
                }
            }
        }

        Rectangle {
            x: WgrTheme.md
            y: 50
            width: parent.width - WgrTheme.md * 2
            height: 1
            color: WgrTheme.t.rowDivider
        }

        // nav entries (6 categories; 4px gap keeps footer breathing room at 420h)
        Column {
            x: WgrTheme.sm
            y: 58
            width: parent.width - WgrTheme.sm * 2
            spacing: WgrTheme.xs

            Repeater {
                model: root.navItems

                Item {
                    objectName: "settingsNavItem" + index
                    property string navLabel: String(modelData)
                    width: parent.width
                    height: 38

                    Rectangle {
                        anchors.fill: parent
                        radius: WgrTheme.rControl
                        color: root.navIndex === index ? WgrTheme.t.accentSoft
                                                       : (navTap.pressed ? WgrTheme.t.rowPress
                                                                         : (hover.hovered ? WgrTheme.t.rowHover : "transparent"))
                        border.width: root.navIndex === index ? 1 : 0
                        border.color: WgrTheme.t.accentBorder
                        Behavior on color { ColorAnimation { duration: WgrTheme.durHover } }
                    }

                    Rectangle {   // active indicator bar
                        x: 0
                        anchors.verticalCenter: parent.verticalCenter
                        width: 3; height: 18; radius: 1.5
                        color: WgrTheme.t.accent
                        opacity: root.navIndex === index ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
                    }

                    WgrIcon {
                        x: WgrTheme.md
                        anchors.verticalCenter: parent.verticalCenter
                        width: 20; height: 20
                        name: root.navIcons[index]
                        color: root.navIndex === index ? WgrTheme.t.accentInk : WgrTheme.t.textDim
                    }

                    Text {
                        x: 40
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        font { family: WgrTheme.fontFamily; pixelSize: 12
                               weight: root.navIndex === index ? Font.DemiBold : Font.Normal }
                        color: root.navIndex === index ? WgrTheme.t.accentInk : WgrTheme.t.text
                    }

                    Rectangle {   // trailing pip when active
                        x: parent.width - width - 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: 5; height: 5; radius: 2.5
                        color: WgrTheme.t.accent
                        opacity: root.navIndex === index ? 1 : 0
                    }

                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { id: navTap; onTapped: root.navIndex = index }
                }
            }
        }

        // rail footer: live theme chip
        Rectangle {
            x: WgrTheme.sm
            y: parent.height - height - WgrTheme.sm
            width: parent.width - WgrTheme.sm * 2
            height: 34
            radius: WgrTheme.rControl
            color: WgrTheme.t.groupFill
            border.width: 1
            border.color: WgrTheme.t.groupBorder

            Rectangle {
                x: WgrTheme.md
                anchors.verticalCenter: parent.verticalCenter
                width: 6; height: 6; radius: 3
                color: WgrTheme.t.accent
            }
            Text {
                x: 26
                anchors.verticalCenter: parent.verticalCenter
                text: WgrTheme.dark ? "深色主题" : "浅色主题"
                font { family: WgrTheme.fontFamily; pixelSize: 11 }
                color: WgrTheme.t.textDim
            }
        }
    }

    // ---- right content area ----
    Column {
        x: rail.x + rail.width + WgrTheme.lg
        y: WgrTheme.lg
        width: parent.width - x - WgrTheme.lg
        spacing: WgrTheme.sm

        // page header
        Row {
            width: parent.width
            height: 30
            spacing: WgrTheme.sm

            Rectangle {
                width: 3; height: 22; radius: 1.5
                anchors.verticalCenter: parent.verticalCenter
                color: WgrTheme.t.accent
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Text {
                    text: root.pageTitles[root.navIndex]
                    font { family: WgrTheme.fontFamily; pixelSize: 15; weight: Font.DemiBold }
                    color: WgrTheme.t.text
                }
                Text {
                    text: root.pageHints[root.navIndex]
                    font { family: WgrTheme.fontFamily; pixelSize: 10 }
                    color: WgrTheme.t.textDim
                }
            }
        }

        // scrollable page host (fits 306px viewport at 420 panel height)
        Item {
            id: contentWrap
            width: parent.width
            height: root.height - WgrTheme.lg * 2 - 30 - 36 - WgrTheme.sm * 2

            Flickable {
                id: flick
                objectName: "settingsFlick"
                anchors.fill: parent
                clip: true
                contentWidth: width
                contentHeight: pageHost.height
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.VerticalFlick
                interactive: contentHeight > height
                onContentYChanged: if (contentY > Math.max(0, contentHeight - height))
                                       contentY = Math.max(0, contentHeight - height)

                Item {
                    id: pageHost
                    opacity: 1
                    width: flick.width - 8
                    height: root.navIndex === 0 ? (p0.item ? p0.item.height : 0)
                          : root.navIndex === 1 ? (p1.item ? p1.item.height : 0)
                          : root.navIndex === 2 ? (p2.item ? p2.item.height : 0)
                          : root.navIndex === 3 ? (p3.item ? p3.item.height : 0)
                          : root.navIndex === 4 ? (p4.item ? p4.item.height : 0)
                          : (p5.item ? p5.item.height : 0)

                    Loader {
                        id: p0
                        width: pageHost.width
                        height: item ? item.height : 0
                        active: root.navIndex === 0
                        visible: active
                        source: "WgrSettingsPageGeneral.qml"
                    }
                    Loader {
                        id: p1
                        width: pageHost.width
                        height: item ? item.height : 0
                        active: root.navIndex === 1
                        visible: active
                        source: "WgrSettingsPageAppearance.qml"
                    }
                    Loader {
                        id: p2
                        width: pageHost.width
                        height: item ? item.height : 0
                        active: root.navIndex === 2
                        visible: active
                        source: "WgrSettingsPageAnnotation.qml"
                    }
                    Loader {
                        id: p3
                        width: pageHost.width
                        height: item ? item.height : 0
                        active: root.navIndex === 3
                        visible: active
                        source: "WgrSettingsPageGesture.qml"
                    }
                    Loader {
                        id: p4
                        width: pageHost.width
                        height: item ? item.height : 0
                        active: root.navIndex === 4
                        visible: active
                        source: "WgrSettingsPageShortcuts.qml"
                    }
                    Loader {
                        id: p5
                        width: pageHost.width
                        height: item ? item.height : 0
                        active: root.navIndex === 5
                        visible: active
                        source: "WgrSettingsPageAbout.qml"
                    }
                }
            }

            // custom slim scrollbar (no QtQuick.Controls dependency)
            Rectangle {
                id: scrollTrack
                anchors.right: parent.right
                y: 0
                width: 4
                height: parent.height
                radius: 2
                color: WgrTheme.t.groupBorder
                opacity: 0.55
                visible: flick.contentHeight > flick.height + 1

                Rectangle {
                    width: 4
                    radius: 2
                    color: WgrTheme.t.accent
                    opacity: 0.80
                    height: Math.max(24, scrollTrack.height * flick.height
                                         / Math.max(1, flick.contentHeight))
                    y: Math.max(0, Math.min(scrollTrack.height - height,
                        (scrollTrack.height - height) * flick.contentY
                        / Math.max(1, flick.contentHeight - flick.height)))
                }
            }
        }

        // version stamp injected via versionText / buildLabel / buildChip
        Rectangle {
            width: parent.width
            height: 36
            radius: WgrTheme.rControl
            color: WgrTheme.t.groupFill
            border.width: 1
            border.color: WgrTheme.t.groupBorder

            Rectangle {
                x: WgrTheme.md
                anchors.verticalCenter: parent.verticalCenter
                width: 6; height: 6; radius: 3
                color: WgrTheme.t.accent
            }
            Text {
                x: 26
                anchors.verticalCenter: parent.verticalCenter
                text: "WGR-ScreenInk " + root.versionText + "   ·   " + root.buildLabel
                font { family: WgrTheme.fontFamily; pixelSize: 11 }
                color: WgrTheme.t.textDim
            }
            Rectangle {
                anchors.right: parent.right
                anchors.rightMargin: WgrTheme.md
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(58, chipText.implicitWidth + 16)
                height: 20; radius: WgrTheme.rPill
                color: WgrTheme.t.accentSoft
                border.width: 1
                border.color: WgrTheme.t.accentBorder
                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: root.buildChip
                    font { family: WgrTheme.fontFamily; pixelSize: 10; weight: Font.DemiBold }
                    color: WgrTheme.t.accentInk
                }
            }
        }
    }

    NumberAnimation {
        id: pageReveal
        target: pageHost
        property: "opacity"
        from: 0
        to: 1
        duration: WgrTheme.durExit
        easing.type: Easing.OutCubic
    }

    Connections {
        target: root
        function onNavIndexChanged() {
            flick.contentY = 0
            // UI-5：页面切换时内容柔和淡入，避免整块硬切闪烁
            pageHost.opacity = 0
            pageReveal.restart()
        }
    }
}