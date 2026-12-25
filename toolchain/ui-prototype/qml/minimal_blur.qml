import QtQuick
import QtQuick.Effects

// Bisect:
//   Box A (yellow): raw ShaderEffectSource shown directly (no MultiEffect)
//   Box B (red):    MultiEffect with source: bg directly (no ShaderEffectSource)
//   Box C (blue):   MultiEffect with ShaderEffectSource (original combo)
Item {
    width: 400
    height: 300

    Rectangle {
        id: bg
        anchors.fill: parent
        color: "#222831"
        Rectangle { x: 20; y: 20; width: 100; height: 100; radius: 50; color: "lime" }
        Text { x: 20; y: 130; text: "sharp source text"; font.pixelSize: 18; color: "white" }
    }

    ShaderEffectSource {
        id: snapShown
        visible: true
        x: 250; y: 20
        width: 120; height: 120
        sourceItem: bg
        textureSize: Qt.size(120, 120)
        sourceRect: Qt.rect(0, 0, 240, 240)
    }
    Rectangle {
        x: 250; y: 20
        width: 120; height: 120
        color: "transparent"
        border.color: "yellow"
        Text { text: "A raw snap"; x: 4; y: 2; color: "yellow"; font.pixelSize: 10 }
    }

    Rectangle {
        id: boxB
        x: 250; y: 150
        width: 120; height: 120
        color: "transparent"
        border.color: "red"
        Text { text: "B ME direct"; x: 4; y: 2; color: "red"; font.pixelSize: 10 }
        MultiEffect {
            anchors.fill: parent
            source: bg
            blurEnabled: true
            blur: 0.62
            blurMax: 48
        }
    }

    ShaderEffectSource {
        id: snapForC
        visible: false
        sourceItem: bg
        textureSize: Qt.size(120, 120)
        sourceRect: Qt.rect(0, 0, 240, 240)
    }

    Rectangle {
        id: boxC
        x: 250; y: 150
        width: 120; height: 120
        color: "transparent"
        border.color: "cyan"
        Text { text: "C ME+snap"; x: 4; y: 2; color: "cyan"; font.pixelSize: 10 }
        MultiEffect {
            anchors.fill: parent
            source: snapForC
            blurEnabled: true
            blur: 0.62
            blurMax: 48
        }
    }

    // Box D: reproduce toolbar geometry - wide flat panel (560x56) with a
    // 280x28 texture. If D fails while C works, thin-panel geometry is the trigger.
    ShaderEffectSource {
        id: snapForD
        visible: false
        sourceItem: bg
        textureSize: Qt.size(280, 28)
        sourceRect: Qt.rect(0, 0, 560, 56)
    }
    Rectangle {
        x: 250; y: 280
        width: 560; height: 56
        color: "transparent"
        border.color: "orange"
        Text { text: "D thin-panel"; x: 4; y: 2; color: "orange"; font.pixelSize: 10 }
        MultiEffect {
            anchors.fill: parent
            source: snapForD
            autoPaddingEnabled: false
            blurEnabled: true
            blur: 0.62
            blurMax: 48
        }
    }

    // Box E: same as D but snapshot.sourceItem comes through a root property
    // (simulating GlassPanel's backdropSource chain)
    property Item extSource: bg
    ShaderEffectSource {
        id: snapForE
        visible: false
        sourceItem: root.extSource
        textureSize: Qt.size(280, 28)
        sourceRect: Qt.rect(0, 0, 560, 56)
    }
    Rectangle {
        x: 250; y: 200
        width: 560; height: 56
        color: "transparent"
        border.color: "magenta"
        Text { text: "E prop-chain"; x: 4; y: 2; color: "magenta"; font.pixelSize: 10 }
        MultiEffect {
            anchors.fill: parent
            source: snapForE
            autoPaddingEnabled: false
            blurEnabled: true
            blur: 0.62
            blurMax: 48
        }
    }

    Rectangle {
        x: 380; y: 20
        width: 10; height: 10
        color: "transparent"
    }
}
