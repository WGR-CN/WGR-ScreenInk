pragma Singleton
import QtQuick

// WGR Independent Design Language — design tokens singleton.
// Visual identity is WGR's own; not a copy of macOS or Fluent.
QtObject {
    id: root

    property bool dark: true

    readonly property QtObject t: dark ? darkT : lightT

    // ---- spacing (4px grid) ----
    readonly property int xs: 4
    readonly property int sm: 8
    readonly property int md: 12
    readonly property int lg: 16
    readonly property int xl: 24
    readonly property int xxl: 32

    // ---- radii ----
    readonly property int rControl: 8
    readonly property int rPanel: 14
    readonly property int rGlass: 18
    readonly property int rPill: 999
    readonly property int rBar: 14   // 批注栏主体圆角（用户验收定稿：较小弧度圆角矩形）

    // ---- motion (UI panels only; never on the ink path) ----
    readonly property int durHover: 120
    readonly property int durPress: 80
    readonly property int durPanel: 200
    readonly property int durGlass: 300
    readonly property int durIndicator: 180

    // ---- ink palette (shared across themes) ----
    readonly property var inkColors: ["#FF3B30", "#FF9F0A", "#0A84FF",
                                      "#30D158", "#BF5AF2", "#1A1D21"]

    readonly property QtObject lightT: QtObject {
        readonly property color bg: "#F4F6F8"
        readonly property color surface: "#FFFFFF"
        readonly property color glassTint: Qt.rgba(1, 1, 1, 0.66)
        readonly property color text: "#1A1D21"
        readonly property color textDim: "#5C6470"
        readonly property color stroke: "#E3E7EB"
        readonly property color accent: "#0E9C94"
        readonly property color accentSoft: Qt.rgba(14, 156, 148, 0.14)
        readonly property color accentText: "#FFFFFF"
        readonly property color danger: "#E5484D"
        readonly property color hoverLayer: Qt.rgba(26, 29, 33, 0.06)
        readonly property real shadowBoost: 1.0
        readonly property color glassNoise: Qt.rgba(0, 0, 0, 0.025)
    }

    readonly property QtObject darkT: QtObject {
        readonly property color bg: "#121417"
        readonly property color surface: "#1B1F24"
        readonly property color glassTint: Qt.rgba(0.094, 0.11, 0.129, 0.72)
        readonly property color text: "#E9EDF1"
        readonly property color textDim: "#8B95A1"
        readonly property color stroke: "#2A3138"
        readonly property color accent: "#2DD4C8"
        readonly property color accentSoft: Qt.rgba(45, 212, 200, 0.16)
        readonly property color accentText: "#0F1A1A"
        readonly property color danger: "#FF6369"
        readonly property color hoverLayer: Qt.rgba(233, 237, 241, 0.08)
        readonly property real shadowBoost: 1.4
        readonly property color glassNoise: Qt.rgba(1, 1, 1, 0.03)
    }

    // Single concrete family: QML does not parse comma fallback lists, and a
    // missing composite name silently disables CJK fallback (tofu boxes).
    readonly property string fontFamily: "Microsoft YaHei UI"
    readonly property string monoFamily: "Consolas"

    function toggleTheme() { root.dark = !root.dark }
}
