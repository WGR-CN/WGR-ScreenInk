import QtQuick

// WGR settings center (UI-2): glass nav rail + grouped cards + switches.
// Layout contract: 640x420 panel inside the 656x508 settings window; nav labels
// and the 39x24 switch contract are relied on by the automated QA harness.
WgrGlassPanel {
    id: root

    property int navIndex: 0
    // version stamp injected by the host scene (component stays bridge-free)
    property string versionText: "v1.1"
    property string buildLabel: "Production"
    // UI-4：真实 GPU 液态玻璃是否已接管（由宿主场景注入；组件保持 bridge-free）
    property bool liveGlass: false
    readonly property string glassEffectDesc: root.liveGlass
        ? "实时 GPU 背景模糊（异常时自动回退伪玻璃）"
        : "自包含半透明玻璃材质，未启用系统实时背景模糊"
    width: 640
    height: 420
    radius: WgrTheme.rPanel

    readonly property var navItems: ["通用", "外观", "手势", "关于"]
    readonly property var navIcons: ["settings", "theme", "gesture", "info"]
    readonly property var pageTitles: ["常规偏好", "视觉风格", "输入与触控", "关于产品"]
    readonly property var pageHints: ["启动、窗口与退出行为", "主题、玻璃与设计规范", "书写与防误触", "版本与开源许可"]
    // card titles per nav page (array of string arrays - QML-safe data)
    readonly property var cardTitles: [
        ["基础行为", "窗口行为"],
        ["主题外观", "设计规范"],
        ["触控书写", "防误触"],
        ["版本信息", "开源许可"]
    ]
    // setting rows per card as "label|description" strings (QML-safe, no object literals)
    // 只有 isSwitchable() 返回 true 的行有真实可操作开关，其余行仅作当前行为说明（行尾标注“说明”）。
    readonly property var cardRows: [
        [
            ["开机自启|登录 Windows 后自动启动 WGR", "放映联动|PowerPoint 放映时自动贴边与翻页", "退出方式|可通过主菜单或托盘菜单退出程序"],
            ["窗口置顶|批注层与工具栏保持置顶", "贴边停靠|工具栏贴屏幕底部，收起后停靠两侧"]
        ],
        [
            ["深浅主题|手动切换深色或浅色界面，并自动保存", "玻璃效果|" + root.glassEffectDesc],
            ["品牌强调色|浅色 #0E9C94，深色 #2DD4C8", "图标描边|统一 1.6 px 线性图标", "圆角体系|8 / 14 / 18 px 与 Pill 胶囊"]
        ],
        [
            ["触控书写|支持触控优先，兼容键鼠与手写笔", "多指手势|支持多指独立书写与多指橡皮擦"],
            ["防误触|多点触控按触点 ID 独立处理", "边缘保护|屏幕边缘控件与书写区域分离"]
        ],
        [
            ["版本信息|WGR-ScreenInk 现代 UI 候选版", "构建类型|独立候选构建，不影响生产 classic"],
            ["开源许可|GPL-3.0-or-later", "项目仓库|github.com/WGR-CN/WGR-ScreenInk"]
        ]
    ]

    // 仅对已有真实后端的状态显示开关，其余行保持说明文本
    function isSwitchable(navIdx, cardIdx, rowIdx) {
        return (navIdx === 0 && cardIdx === 0 && rowIdx === 0)
            || (navIdx === 1 && cardIdx === 0 && rowIdx === 0)
    }
    function switchChecked(navIdx, cardIdx, rowIdx) {
        if (navIdx === 0 && cardIdx === 0 && rowIdx === 0) return bridge.autostart
        if (navIdx === 1 && cardIdx === 0 && rowIdx === 0) return WgrTheme.dark
        return false
    }
    function toggleRow(navIdx, cardIdx, rowIdx) {
        if (navIdx === 0 && cardIdx === 0 && rowIdx === 0) bridge.autostartToggleRequested()
        else if (navIdx === 1 && cardIdx === 0 && rowIdx === 0) WgrTheme.toggleTheme()
    }

    // ---- left navigation rail ----
    Rectangle {
        id: rail
        x: WgrTheme.lg
        y: WgrTheme.lg
        width: 164
        height: parent.height - WgrTheme.lg * 2
        radius: WgrTheme.rPanel
        color: WgrTheme.t.surfaceInset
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
            y: 56
            width: parent.width - WgrTheme.md * 2
            height: 1
            color: WgrTheme.t.stroke
            opacity: 0.55
        }

        // nav entries
        Column {
            x: WgrTheme.sm
            y: 68
            width: parent.width - WgrTheme.sm * 2
            spacing: WgrTheme.xs

            Repeater {
                model: root.navItems

                Item {
                    width: parent.width
                    height: 40

                    Rectangle {
                        anchors.fill: parent
                        radius: WgrTheme.rControl
                        color: root.navIndex === index ? WgrTheme.t.accentSoft
                                                       : (hover.hovered ? WgrTheme.t.rowHover : "transparent")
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
                        x: 44
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        font { family: WgrTheme.fontFamily; pixelSize: 13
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
                    TapHandler { onTapped: root.navIndex = index }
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
        spacing: 10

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

        Repeater {
            model: root.cardTitles[root.navIndex]

            Rectangle {
                readonly property int cardIdx: index
                width: parent.width
                height: cardContent.height + WgrTheme.xl
                radius: WgrTheme.rPanel
                color: WgrTheme.t.surfaceRaised
                border.width: 1
                border.color: WgrTheme.t.glassOutline

                Rectangle {   // top rim highlight
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
                    height: 1
                    color: WgrTheme.t.glassRimTop
                    opacity: WgrTheme.dark ? 0.30 : 0.75
                }

                Column {
                    id: cardContent
                    x: WgrTheme.md
                    y: WgrTheme.md
                    width: parent.width - WgrTheme.md * 2
                    spacing: 4

                    Row {
                        height: 20
                        spacing: 6
                        Rectangle {
                            width: 3; height: 12; radius: 1.5
                            anchors.verticalCenter: parent.verticalCenter
                            color: WgrTheme.t.accent
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData
                            font { family: WgrTheme.fontFamily; pixelSize: 12; weight: Font.DemiBold }
                            color: WgrTheme.t.text
                        }
                    }

                    // setting rows: "label|description" string -> split for display
                    Repeater {
                        model: root.cardRows[root.navIndex][cardIdx]

                        Item {
                            readonly property bool switchable:
                                root.isSwitchable(root.navIndex, cardIdx, index)
                            width: parent.width
                            height: 36

                            Rectangle {   // hairline divider between rows
                                anchors { left: parent.left; right: parent.right; top: parent.top }
                                height: 1
                                color: WgrTheme.t.stroke
                                opacity: 0.42
                                visible: index > 0
                            }

                            Rectangle {   // hover feedback for live rows
                                anchors.fill: parent
                                anchors.margins: -4
                                radius: WgrTheme.rControl
                                color: WgrTheme.t.rowHover
                                opacity: switchable && rowHover.hovered ? 1 : 0
                                Behavior on opacity { NumberAnimation { duration: WgrTheme.durHover } }
                            }

                            Column {
                                width: switchable ? parent.width - 56 : parent.width - 34
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1

                                Text {
                                    text: modelData.split("|")[0]
                                    font { family: WgrTheme.fontFamily; pixelSize: 12 }
                                    color: WgrTheme.t.text
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.split("|")[1]
                                    font { family: WgrTheme.fontFamily; pixelSize: 11 }
                                    color: WgrTheme.t.textDim
                                    elide: Text.ElideRight
                                }
                            }

                            WgrSwitch {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                visible: switchable
                                checked: root.switchChecked(root.navIndex, cardIdx, index)
                                onToggled: root.toggleRow(root.navIndex, cardIdx, index)
                            }

                            // 非开关行明确标记为只读说明，避免被误认为可操作设置
                            Text {
                                anchors.right: parent.right
                                anchors.rightMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                visible: !switchable
                                text: "说明"
                                font { family: WgrTheme.fontFamily; pixelSize: 10 }
                                color: WgrTheme.t.textDim
                                opacity: 0.75
                            }

                            HoverHandler { id: rowHover; cursorShape: switchable ? Qt.PointingHandCursor : Qt.ArrowCursor }
                        }
                    }
                }
            }
        }

        // version stamp injected via versionText / buildLabel properties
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
                width: 58; height: 20; radius: WgrTheme.rPill
                color: WgrTheme.t.accentSoft
                border.width: 1
                border.color: WgrTheme.t.accentBorder
                Text {
                    anchors.centerIn: parent
                    text: "UI-3 候选"
                    font { family: WgrTheme.fontFamily; pixelSize: 10; weight: Font.DemiBold }
                    color: WgrTheme.t.accentInk
                }
            }
        }
    }
}