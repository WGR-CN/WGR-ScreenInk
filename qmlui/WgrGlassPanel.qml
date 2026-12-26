import QtQuick
import QtQuick.Effects

// WGR Liquid Glass material (UI-2).
// Layers: backend blur hook (kept for embedded backdrops) -> base tint ->
// vertical specular gradient -> brand aura -> top rim light -> grain -> content,
// wrapped by an outer hairline and soft layered shadow.
// When backdropSource is null (production), the tint/gradient path renders as a
// self-contained translucent material without any black fallback.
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
    property real noiseOpacity: WgrTheme.dark ? 0.045 : 0.03
    property real radius: WgrTheme.rGlass
    property bool live: true          // freeze when static (frame discipline)
    // UI-4: true = 真实 GPU Liquid Glass 窗口已在面板后方合成，隐藏本组件内的伪玻璃材质层
    // （tint / 渐变 / aura / 噪点 / 顶高光），仅保留内容、阴影与描边。
    // 默认 false，保持与 UI-3 / 独立组件测试完全一致的自包含伪玻璃外观。
    property bool liveBackdrop: false
    property bool showOutline: true
    property bool shadowEnabled: true
    property real shadowOpacity: WgrTheme.dark ? 1.0 : 0.85
    default property alias content: contentArea.data

    // Geometry proxy properties: mapToItem() is a JS call whose result QML
    // bindings do NOT track, so the mapped origin would otherwise be evaluated
    // once before layout and never refresh. Reading the tracked proxies inside
    // the binding forces re-evaluation whenever the panel lands or resizes.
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
        recursive: false
        live: root.live
        textureSize: Qt.size(Math.max(2, root.width * root.downsample),
                             Math.max(2, root.height * root.downsample))
        sourceRect: Qt.rect(root.mappedOrigin.x, root.mappedOrigin.y,
                            root.width, root.height)
    }

    // ---- soft layered ambient shadow (drawn in the transparent window margin) ----
    Rectangle {
        visible: root.shadowEnabled
        anchors.fill: parent
        anchors.leftMargin: -6; anchors.rightMargin: -6
        anchors.topMargin: -2; anchors.bottomMargin: -10
        radius: root.radius + 6
        color: WgrTheme.t.glassShadowSoft
        opacity: 0.30 * root.shadowOpacity * WgrTheme.t.shadowBoost
    }
    Rectangle {
        visible: root.shadowEnabled
        anchors.fill: parent
        anchors.leftMargin: -3; anchors.rightMargin: -3
        anchors.topMargin: -1; anchors.bottomMargin: -6
        radius: root.radius + 3
        color: WgrTheme.t.glassShadow
        opacity: 0.22 * root.shadowOpacity
    }
    Rectangle {
        visible: root.shadowEnabled
        anchors.fill: parent
        anchors.leftMargin: -1; anchors.rightMargin: -1
        anchors.topMargin: 1; anchors.bottomMargin: -3
        radius: root.radius + 1
        color: WgrTheme.t.glassShadow
        opacity: 0.34 * root.shadowOpacity
    }

    Item {
        id: body
        anchors.fill: parent

        // blurred backdrop (kept for when a real backdrop item is supplied)
        // autoPadding disabled: on thin panels (toolbar pill 56px) the auto
        // padding (blur radius ~30px) exceeded the item height and Qt 6.8.3
        // silently skipped rendering the whole effect.
        MultiEffect {
            visible: !root.liveBackdrop
            anchors.fill: parent
            source: snapshot
            autoPaddingEnabled: false
            blurEnabled: true
            blur: root.blurStrength
            blurMax: root.blurMax
            saturation: 0.06
        }

        // base frosted tint (tested by QA; must remain theme-driven)
        Rectangle {
            visible: !root.liveBackdrop
            anchors.fill: parent
            radius: root.radius
            color: root.tint
        }

        // vertical liquid-glass gradient: lit top -> clear middle -> weighted base
        Rectangle {
            visible: !root.liveBackdrop
            anchors.fill: parent
            radius: root.radius
            gradient: Gradient {
                GradientStop { position: 0.0; color: WgrTheme.t.glassSheenTop }
                GradientStop { position: 0.42; color: WgrTheme.t.glassSheenMid }
                GradientStop { position: 1.0; color: WgrTheme.t.glassShadeBottom }
            }
        }

        // subtle brand aura breathing from the top edge (WGR teal)
        Rectangle {
            visible: !root.liveBackdrop
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            height: Math.min(48, parent.height * 0.62)
            radius: root.radius
            gradient: Gradient {
                GradientStop { position: 0.0; color: WgrTheme.t.glassAccentAura }
                GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0) }
            }
            opacity: 0.75
        }

        // top specular rim: bright centre fading into the corners
        Rectangle {
            visible: !root.liveBackdrop
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.leftMargin: Math.max(10, root.radius * 0.7)
            anchors.rightMargin: Math.max(10, root.radius * 0.7)
            anchors.topMargin: 1
            height: 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 0.5; color: WgrTheme.t.glassRimTop }
                GradientStop { position: 1.0; color: "transparent" }
            }
            opacity: 0.9
        }

        // fine noise grain (static, repainted only on theme change)
        Canvas {
            id: noise
            visible: !root.liveBackdrop
            anchors.fill: parent
            opacity: root.noiseOpacity
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                ctx.fillStyle = WgrTheme.dark ? "#FFFFFF" : "#000000";
                // deterministic grain: stable across theme repaints, no RNG state
                const seed = 1103515245;
                let state = 12345;
                for (let i = 0; i < 220; ++i) {
                    state = (state * seed + 12345) & 0x7fffffff;
                    const gx = (state % 997) / 997 * width;
                    state = (state * seed + 12345) & 0x7fffffff;
                    const gy = (state % 991) / 991 * height;
                    state = (state * seed + 12345) & 0x7fffffff;
                    ctx.globalAlpha = ((state % 100) / 100) * 0.5 + 0.25;
                    ctx.fillRect(gx, gy, 1, 1);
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

    // outer hairline + inner lens rim
    Rectangle {
        visible: root.showOutline
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.color: WgrTheme.t.glassOutline
        border.width: 1
    }
    Rectangle {
        visible: root.showOutline
        anchors.fill: parent
        anchors.margins: 1
        radius: Math.max(0, root.radius - 1)
        color: "transparent"
        border.color: WgrTheme.t.glassRimSide
        border.width: 1
        opacity: 0.55
    }
}