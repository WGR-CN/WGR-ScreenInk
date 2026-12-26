pragma Singleton
import QtQuick

// WGR Independent Design Language — design tokens singleton.
// UI-2: Windows 11 Fluent structure + Apple Liquid Glass material, 4px grid.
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

    // ---- radii (allowed set: 8 / 14 / 18 / Pill) ----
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
    readonly property int durExit: 140

    // ---- ink palette (shared across themes) ----
    readonly property var inkColors: ["#FF3B30", "#FF9F0A", "#0A84FF",
                                      "#30D158", "#BF5AF2", "#1A1D21"]

    // ---- brand accents (UI-2 spec) ----
    readonly property color brandLight: "#0E9C94"
    readonly property color brandDark: "#2DD4C8"

    readonly property QtObject lightT: QtObject {
        readonly property color bg: "#F4F6F8"
        readonly property color surface: "#FFFFFF"
        readonly property color glassTint: Qt.rgba(1, 1, 1, 0.76)
        readonly property color glassSheenTop: Qt.rgba(1, 1, 1, 0.46)
        readonly property color glassSheenMid: Qt.rgba(1, 1, 1, 0.0)
        readonly property color glassShadeBottom: Qt.rgba(0.06, 0.09, 0.13, 0.07)
        readonly property color glassRimTop: Qt.rgba(1, 1, 1, 0.95)
        readonly property color glassRimSide: Qt.rgba(1, 1, 1, 0.60)
        readonly property color glassOutline: Qt.rgba(0.06, 0.09, 0.13, 0.14)
        readonly property color glassOutlineStrong: Qt.rgba(0.06, 0.09, 0.13, 0.22)
        readonly property color glassShadow: Qt.rgba(0.06, 0.09, 0.13, 0.26)
        readonly property color glassShadowSoft: Qt.rgba(0.06, 0.09, 0.13, 0.12)
        readonly property color glassAccentAura: Qt.rgba(14 / 255, 156 / 255, 148 / 255, 0.10)
        readonly property color groupFill: Qt.rgba(1, 1, 1, 0.34)
        readonly property color groupBorder: Qt.rgba(1, 1, 1, 0.55)
        readonly property color surfaceInset: Qt.rgba(1, 1, 1, 0.55)
        readonly property color surfaceRaised: Qt.rgba(1, 1, 1, 0.82)
        // Settings-2：设置中心可读性专用表面（仍保留玻璃通透感，不牺牲文字对比度）
        readonly property color settingsRail: Qt.rgba(1, 1, 1, 0.62)
        readonly property color settingsCard: Qt.rgba(1, 1, 1, 0.88)
        readonly property color rowDivider: Qt.rgba(0.06, 0.09, 0.13, 0.10)
        readonly property color badgeFill: Qt.rgba(1, 1, 1, 0.55)
        readonly property color badgeBorder: Qt.rgba(0.06, 0.09, 0.13, 0.12)
        readonly property color text: "#1A1D21"
        readonly property color textDim: "#434B55"
        readonly property color textFaint: Qt.rgba(26 / 255, 29 / 255, 33 / 255, 0.42)
        readonly property color stroke: "#E3E7EB"
        readonly property color accent: "#0E9C94"
        readonly property color accentInk: "#06524E"
        readonly property color accentSoft: Qt.rgba(14, 156, 148, 0.14)
        readonly property color accentBorder: Qt.rgba(14 / 255, 156 / 255, 148 / 255, 0.36)
        readonly property color accentHalo: Qt.rgba(14 / 255, 156 / 255, 148 / 255, 0.20)
        readonly property color accentLine: Qt.rgba(14 / 255, 156 / 255, 148 / 255, 0.48)
        readonly property color accentText: "#FFFFFF"
        readonly property color danger: "#E5484D"
        readonly property color dangerSoft: Qt.rgba(229 / 255, 72 / 255, 77 / 255, 0.10)
        readonly property color dangerBorder: Qt.rgba(229 / 255, 72 / 255, 77 / 255, 0.32)
        readonly property color hoverLayer: Qt.rgba(26, 29, 33, 0.06)
        readonly property color rowHover: Qt.rgba(0.10, 0.12, 0.15, 0.055)
        readonly property color rowPress: Qt.rgba(0.10, 0.12, 0.15, 0.10)
        readonly property real shadowBoost: 1.0
        readonly property color glassNoise: Qt.rgba(0, 0, 0, 0.025)
    }

    readonly property QtObject darkT: QtObject {
        readonly property color bg: "#121417"
        readonly property color surface: "#1B1F24"
        readonly property color glassTint: Qt.rgba(0.055, 0.068, 0.088, 0.70)
        readonly property color glassSheenTop: Qt.rgba(1, 1, 1, 0.13)
        readonly property color glassSheenMid: Qt.rgba(1, 1, 1, 0.0)
        readonly property color glassShadeBottom: Qt.rgba(0, 0, 0, 0.30)
        readonly property color glassRimTop: Qt.rgba(1, 1, 1, 0.30)
        readonly property color glassRimSide: Qt.rgba(1, 1, 1, 0.10)
        readonly property color glassOutline: Qt.rgba(1, 1, 1, 0.13)
        readonly property color glassOutlineStrong: Qt.rgba(1, 1, 1, 0.24)
        readonly property color glassShadow: Qt.rgba(0, 0, 0, 0.50)
        readonly property color glassShadowSoft: Qt.rgba(0, 0, 0, 0.30)
        readonly property color glassAccentAura: Qt.rgba(45 / 255, 212 / 255, 200 / 255, 0.13)
        readonly property color groupFill: Qt.rgba(0.02, 0.03, 0.045, 0.45)
        readonly property color groupBorder: Qt.rgba(1, 1, 1, 0.075)
        readonly property color surfaceInset: Qt.rgba(0.02, 0.03, 0.045, 0.55)
        readonly property color surfaceRaised: Qt.rgba(0.025, 0.035, 0.05, 0.62)
        readonly property color settingsRail: Qt.rgba(0.02, 0.03, 0.045, 0.66)
        readonly property color settingsCard: Qt.rgba(0.03, 0.045, 0.065, 0.82)
        readonly property color rowDivider: Qt.rgba(1, 1, 1, 0.08)
        readonly property color badgeFill: Qt.rgba(1, 1, 1, 0.06)
        readonly property color badgeBorder: Qt.rgba(1, 1, 1, 0.10)
        readonly property color text: "#E9EDF1"
        // UI-4.1 可读性：次级文字提亮（#B6C0CC），配合卡片/胶囊局部深色遮罩
        readonly property color textDim: "#B6C0CC"
        readonly property color textFaint: Qt.rgba(233 / 255, 237 / 255, 241 / 255, 0.40)
        readonly property color stroke: "#2A3138"
        readonly property color accent: "#2DD4C8"
        readonly property color accentInk: "#2DD4C8"
        readonly property color accentSoft: Qt.rgba(45, 212, 200, 0.16)
        readonly property color accentBorder: Qt.rgba(45 / 255, 212 / 255, 200 / 255, 0.44)
        readonly property color accentHalo: Qt.rgba(45 / 255, 212 / 255, 200 / 255, 0.24)
        readonly property color accentLine: Qt.rgba(45 / 255, 212 / 255, 200 / 255, 0.58)
        readonly property color accentText: "#0F1A1A"
        readonly property color danger: "#FF6369"
        readonly property color dangerSoft: Qt.rgba(255 / 255, 99 / 255, 105 / 255, 0.12)
        readonly property color dangerBorder: Qt.rgba(255 / 255, 99 / 255, 105 / 255, 0.36)
        readonly property color hoverLayer: Qt.rgba(233, 237, 241, 0.08)
        readonly property color rowHover: Qt.rgba(0.91, 0.93, 0.95, 0.075)
        readonly property color rowPress: Qt.rgba(0.91, 0.93, 0.95, 0.12)
        readonly property real shadowBoost: 1.4
        readonly property color glassNoise: Qt.rgba(1, 1, 1, 0.03)
    }

    // Single concrete family: QML does not parse comma fallback lists, and a
    // missing composite name silently disables CJK fallback (tofu boxes).
    readonly property string fontFamily: "Microsoft YaHei UI"
    readonly property string monoFamily: "Consolas"

    function toggleTheme() { root.dark = !root.dark }
}