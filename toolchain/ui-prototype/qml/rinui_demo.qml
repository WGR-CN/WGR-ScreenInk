import QtQuick
import QtQuick.Controls.Basic

// Comparison page shell: loads the native RinUI demo through a Loader so a
// missing dependency (Qt5Compat.GraphicalEffects is not shipped in this Qt
// install) degrades into an explanatory page instead of a load failure.
// That outcome is itself a research data point for the RinUI adoption report.
Rectangle {
    width: 980
    height: 640
    color: "#202020"

    Loader {
        id: rinuiLoader
        anchors.fill: parent
        source: "rinui_page.qml"
    }

    Column {
        anchors.centerIn: parent
        spacing: 16
        visible: rinuiLoader.status === Loader.Error

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "RinUI 对照页无法加载：缺少 Qt5Compat.GraphicalEffects 模块"
            font.pixelSize: 18
            color: "#FFD079"
            horizontalAlignment: Text.AlignHCenter
        }

        Text {
            width: 640
            anchors.horizontalCenter: parent.horizontalCenter
            wrapMode: Text.WordWrap
            text: "源码静态分析已确认：RinUI 的 17 个 QML 文件依赖 Qt5Compat（OpacityMask/DropShadow），而本机 Qt 6.8.3（aqtinstall 安装）未包含该模块。\n\n结论：直接采用 RinUI 需先用 aqt 增量补装 qt5compat（非工具链升级）；本项目推荐路线为借鉴自研（GlassPanel 仅用 QtQuick.Effects，零 Qt5Compat 依赖），详见 RINUI_RESEARCH.md。"
            font.pixelSize: 13
            color: "#CCCCCC"
            horizontalAlignment: Text.AlignHCenter
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "vendor/rinui-wheel 内含 RinUI 0.5.0 源码与资源，供组件级对照"
            font.pixelSize: 11
            color: "#888888"
        }
    }
}
