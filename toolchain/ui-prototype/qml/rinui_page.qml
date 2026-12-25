import QtQuick
import QtQuick.Controls.Basic
import RinUI 1.0

// Comparison page: native RinUI (Fluent) widgets loaded from the vendored
// wheel via engine.addImportPath. Standalone URL - not part of the WGR
// prototype flow. If RinUI internals require Python hooks this page may
// fail to load; that outcome is itself a调研 data point.
Rectangle {
    width: 980
    height: 640
    color: Theme.res ? Theme.res["SystemFillColorSolidNeutralBackground"] : "#202020"

    Column {
        anchors.centerIn: parent
        spacing: 24

        Text {
            text: "RinUI 对照页 - Fluent Design components from vendored wheel"
            font.pixelSize: 20
            color: Theme.res ? Theme.res["TextFillColorPrimary"] : "#FFFFFF"
            horizontalAlignment: Text.AlignHCenter
        }

        Row {
            spacing: 16
            Button {
                text: qsTr("RinUI Button")
            }
            PillButton {
                text: qsTr("PillButton")
            }
            ToggleButton {
                text: qsTr("ToggleButton")
            }
        }

        Row {
            spacing: 16
            Switch {
                text: qsTr("Switch")
            }
            Slider {
                width: 240
            }
        }

        Card {
            width: 420
            height: 96
            Text {
                anchors.centerIn: parent
                text: "Card - Fluent card surface"
                color: Theme.res ? Theme.res["TextFillColorSecondary"] : "#DDDDDD"
            }
        }
    }
}
