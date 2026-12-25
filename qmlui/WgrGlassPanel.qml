import QtQuick
import QtQuick.Effects

// WGR glass material: REAL background blur via ShaderEffectSource +
// MultiEffect (GPU gaussian). Never a fake QSS translucency.
// Layers: backdrop snapshot -> blur -> tint -> noise grain -> rounded mask.
// Rounded clipping uses an inline signed-distance ShaderEffect so we do not
// need the Qt5Compat module (fewer runtime deps than RinUI requires).
Item {
    id: root

    // the background Item to blur (usually the demo "slide" layer)
    // NOTE: assigned imperatively (not bound) below. When the panel is
    // instantiated, external bindings (backdropSource: someItem) apply AFTER
    // the internal snapshot was created with sourceItem: null; in Qt 6.8.3 a
    // ShaderEffectSource whose sourceItem goes null -> item through a binding
    // chain may never rebuild its texture, leaving the MultiEffect silently
    // empty. Command-style assignment avoids the whole timing class.
    property Item backdropSource: null
    onBackdropSourceChanged: snapshot.sourceItem = backdropSource
    Component.onCompleted: snapshot.sourceItem = backdropSource
    property real blurStrength: 0.62
    property real blurMax: 48
    property real downsample: 0.5
    property color tint: WgrTheme.t.glassTint
    property real noiseOpacity: WgrTheme.dark ? 0.05 : 0.035
    property real radius: WgrTheme.rGlass
    property bool live: true          // freeze when static (frame discipline)
    property bool showOutline: true
    default property alias content: contentArea.data

    // Geometry proxy properties: mapToItem() is a JS call whose result QML
    // bindings do NOT track, so the mapped origin would otherwise be evaluated
    // once before layout and never refresh. Reading the tracked proxies inside
    // the binding forces re-evaluation whenever the panel lands or resizes.
    // mapToItem(target, 0, 0) maps the panel ORIGIN (local 0,0) into the
    // backdrop's coordinate system - never pass scene coordinates as args.
    readonly property real _geoX: root.x
    readonly property real _geoY: root.y
    readonly property point mappedOrigin: {
        const gx = root._geoX
        const gy = root._geoY
        if (!root.backdropSource)
            return Qt.point(0, 0)
        return root.mapToItem(root.backdropSource, 0, 0)
    }

    ShaderEffectSource {
        id: snapshot
        visible: false
        sourceItem: null   // assigned imperatively by onBackdropSourceChanged
        recursive: false   // no self-reference in the backdrop subtree; avoids
                           // software-renderer recursive-texture ghosting
        live: root.live
        textureSize: Qt.size(Math.max(2, root.width * root.downsample),
                             Math.max(2, root.height * root.downsample))
        sourceRect: Qt.rect(root.mappedOrigin.x, root.mappedOrigin.y,
                            root.width, root.height)
    }

    // glass body. No shader mask for now: blur layer stays rectangular and
    // the rounded tint + hairline outline carry the pill shape. A qsb-compiled
    // SDF mask (or Qt5Compat) is the production-grade upgrade path.
    Item {
        id: body
        anchors.fill: parent

        // blurred backdrop (rectangular - edge softened by blur + tint)
        // autoPadding disabled: on thin panels (toolbar pill 56px) the auto
        // padding (blur radius ~30px) exceeded the item height and Qt 6.8.3
        // silently skipped rendering the whole effect.
        MultiEffect {
            anchors.fill: parent
            source: snapshot
            autoPaddingEnabled: false
            blurEnabled: true
            blur: root.blurStrength
            blurMax: root.blurMax
            saturation: 0.06
        }

        // tint wash
        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: root.tint
        }

        // fine noise grain (static, repainted only on theme change)
        Canvas {
            id: noise
            anchors.fill: parent
            opacity: root.noiseOpacity
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                ctx.fillStyle = WgrTheme.dark ? "#FFFFFF" : "#000000";
                for (let i = 0; i < 240; ++i) {
                    ctx.globalAlpha = Math.random() * 0.5 + 0.25;
                    ctx.fillRect(Math.random() * width,
                                 Math.random() * height, 1, 1);
                }
            }
            Component.onCompleted: requestPaint()
            Connections {
                target: WgrTheme
                function onDarkChanged() { noise.requestPaint(); }
            }
        }

        // real panel content (default property children land here)
        Item {
            id: contentArea
            anchors.fill: parent
        }
    }

    // hairline outline
    Rectangle {
        visible: root.showOutline
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.color: WgrTheme.t.stroke
        border.width: 1
        opacity: 0.7
    }
}
