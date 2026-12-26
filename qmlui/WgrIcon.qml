import QtQuick

// WGR icon set (UI-2): 24-grid stroked glyphs, unified 1.6px stroke, round caps.
// No external assets; strokes recolor with the theme.
Canvas {
    id: root

    property string name: ""
    property color color: WgrTheme.t.textDim
    property real strokeWidth: 1.6
    property bool active: false

    width: 24; height: 24
    antialiasing: true
    onColorChanged: requestPaint()
    onNameChanged: requestPaint()
    onActiveChanged: requestPaint()
    onStrokeWidthChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onScaleChanged: requestPaint()

    // "A" uses CANVAS arc semantics: ["A", cx, cy, radius, startRad, endRad, ccw]
    function glyph(p) {
        switch (p) {
        case "pen":        return [["M", 5.2, 18.8], ["L", 6.9, 14.5], ["L", 15.8, 5.6],
                                   ["C", 16.5, 4.9, 17.5, 4.9, 18.3, 5.7],
                                   ["C", 19.1, 6.5, 19.1, 7.5, 18.4, 8.2],
                                   ["L", 9.5, 17.1], ["L", 5.2, 18.8], ["Z"],
                                   ["M", 14.7, 6.7], ["L", 17.3, 9.3]];
        case "highlighter": return [["M", 8.0, 14.8], ["L", 14.9, 7.9], ["L", 18.1, 11.1],
                                    ["L", 11.2, 18.0], ["L", 7.0, 18.8], ["L", 8.0, 14.8], ["Z"],
                                    ["M", 13.2, 9.6], ["L", 16.4, 12.8],
                                    ["M", 4.8, 20.3], ["L", 19.2, 20.3]];
        case "eraser":     return [["M", 6.4, 17.2], ["L", 14.2, 9.4], ["L", 18.4, 13.6],
                                   ["L", 11.8, 20.2], ["L", 8.4, 20.2], ["L", 6.4, 17.2], ["Z"],
                                   ["M", 10.4, 13.2], ["L", 14.6, 17.4],
                                   ["M", 4.8, 20.2], ["L", 8.4, 20.2]];
        case "cursor":     return [["M", 7.8, 4.6], ["L", 18.2, 12.1], ["L", 13.2, 13.2],
                                   ["L", 15.3, 18.9], ["L", 13.0, 19.8], ["L", 10.9, 14.1],
                                   ["L", 7.8, 16.2], ["L", 7.8, 4.6], ["Z"]];
        case "undo":       return [["M", 9.2, 6.4], ["L", 5.2, 10.4], ["L", 9.2, 14.4],
                                   ["M", 5.2, 10.4], ["L", 13.0, 10.4],
                                   ["C", 16.2, 10.4, 18.4, 12.7, 18.4, 15.9],
                                   ["C", 18.4, 17.9, 17.4, 19.3, 16.3, 20.0]];
        case "redo":       return [["M", 14.8, 6.4], ["L", 18.8, 10.4], ["L", 14.8, 14.4],
                                   ["M", 18.8, 10.4], ["L", 11.0, 10.4],
                                   ["C", 7.8, 10.4, 5.6, 12.7, 5.6, 15.9],
                                   ["C", 5.6, 17.9, 6.6, 19.3, 7.7, 20.0]];
        case "clear":      return [["M", 6.2, 8.0], ["L", 17.8, 8.0],
                                   ["M", 9.6, 8.0], ["L", 9.6, 5.6], ["L", 14.4, 5.6], ["L", 14.4, 8.0],
                                   ["M", 8.1, 8.0], ["L", 9.0, 19.3], ["L", 15.0, 19.3], ["L", 15.9, 8.0],
                                   ["M", 11.0, 11.2], ["L", 11.0, 16.3],
                                   ["M", 13.0, 11.2], ["L", 13.0, 16.3]];
        case "palette":    return [["M", 12.0, 4.2],
                                   ["C", 16.4, 4.2, 19.8, 7.6, 19.8, 12.0],
                                   ["C", 19.8, 14.5, 18.2, 16.2, 16.2, 16.5],
                                   ["C", 14.9, 16.7, 14.2, 17.4, 14.2, 18.5],
                                   ["C", 14.2, 19.6, 13.3, 20.3, 12.0, 20.3],
                                   ["C", 7.4, 20.3, 4.2, 16.8, 4.2, 12.2],
                                   ["C", 4.2, 7.7, 7.6, 4.2, 12.0, 4.2], ["Z"]];
        case "settings":   return [["M", 4.4, 7.5], ["L", 6.8, 7.5], ["M", 11.2, 7.5], ["L", 19.6, 7.5],
                                   ["A", 9.0, 7.5, 2.2, 0, 6.283, false],
                                   ["M", 4.4, 12.0], ["L", 12.8, 12.0], ["M", 17.2, 12.0], ["L", 19.6, 12.0],
                                   ["A", 15.0, 12.0, 2.2, 0, 6.283, false],
                                   ["M", 4.4, 16.5], ["L", 8.3, 16.5], ["M", 12.7, 16.5], ["L", 19.6, 16.5],
                                   ["A", 10.5, 16.5, 2.2, 0, 6.283, false]];
        case "dots":       return [];
        case "close":      return [["M", 6.5, 6.5], ["L", 17.5, 17.5],
                                   ["M", 17.5, 6.5], ["L", 6.5, 17.5]];
        case "check":      return [["M", 5.2, 12.5], ["L", 10.0, 17.3], ["L", 18.8, 7.2]];
        case "chevronUp":  return [["M", 6.2, 14.8], ["L", 12.0, 9.0], ["L", 17.8, 14.8]];
        case "chevronDown": return [["M", 6.2, 9.2], ["L", 12.0, 15.0], ["L", 17.8, 9.2]];
        case "theme":      return [["A", 12, 12, 3.8, 0, 6.283, false],
                                   ["M", 12, 3.2], ["L", 12, 5.4], ["M", 12, 18.6], ["L", 12, 20.8],
                                   ["M", 3.2, 12], ["L", 5.4, 12], ["M", 18.6, 12], ["L", 20.8, 12],
                                   ["M", 5.8, 5.8], ["L", 7.4, 7.4], ["M", 16.6, 16.6], ["L", 18.2, 18.2],
                                   ["M", 18.2, 5.8], ["L", 16.6, 7.4], ["M", 7.4, 16.6], ["L", 5.8, 18.2]];
        case "gesture":    return [["M", 12.0, 4.2], ["L", 12.0, 11.0],
                                   ["C", 12.0, 12.3, 10.6, 12.9, 9.7, 12.1],
                                   ["L", 8.0, 10.7], ["C", 7.2, 10.1, 6.2, 10.8, 6.7, 11.8],
                                   ["L", 8.4, 15.9], ["C", 9.2, 17.7, 10.9, 18.9, 13.0, 18.9],
                                   ["L", 14.4, 18.9], ["C", 16.9, 18.9, 18.5, 17.1, 18.5, 14.6],
                                   ["L", 18.5, 11.8], ["C", 18.5, 10.8, 17.2, 10.4, 16.4, 11.2],
                                   ["L", 16.4, 12.4],
                                   ["M", 14.2, 10.8], ["L", 14.2, 12.2]];
        case "info":       return [["A", 12, 12, 8.4, 0, 6.283, false],
                                   ["M", 12.0, 11.2], ["L", 12.0, 16.6]];
        case "keyboard":   return [["M", 4.2, 7.0], ["L", 19.8, 7.0], ["L", 19.8, 17.0],
                                   ["L", 4.2, 17.0], ["Z"],
                                   ["M", 7.4, 10.2], ["L", 7.5, 10.2],
                                   ["M", 10.4, 10.2], ["L", 10.5, 10.2],
                                   ["M", 13.4, 10.2], ["L", 13.5, 10.2],
                                   ["M", 16.4, 10.2], ["L", 16.5, 10.2],
                                   ["M", 7.6, 13.6], ["L", 16.4, 13.6]];
        default:           return [];
        }
    }

    onPaint: {
        const ctx = getContext("2d");
        ctx.clearRect(0, 0, width, height);
        if (width <= 0 || height <= 0) return;
        // UI-5: fit the 24-grid glyph into the item box and compensate for
        // both the fit scale and any QML item scale so the rendered stroke
        // stays at the design-spec thickness (1.6 px by default) everywhere.
        const fit = Math.max(0.01, Math.min(width / 24, height / 24));
        const itemScale = Math.max(0.01, Math.abs(root.scale));
        ctx.save();
        ctx.translate((width - 24 * fit) / 2, (height - 24 * fit) / 2);
        ctx.scale(fit, fit);
        ctx.strokeStyle = Qt.rgba(color.r, color.g, color.b, 1);
        ctx.fillStyle = ctx.strokeStyle;
        ctx.lineWidth = strokeWidth / Math.max(0.01, fit * itemScale);
        ctx.lineCap = "round";
        ctx.lineJoin = "round";

        if (name === "dots") {
            const pts = [6, 12, 18];
            for (let i = 0; i < 3; ++i) {
                ctx.beginPath();
                ctx.arc(pts[i], 12, 1.45, 0, 6.283);
                ctx.fill();
            }
            ctx.restore();
            return;
        }

        const segs = glyph(name);
        ctx.beginPath();
        let started = false;
        for (let i = 0; i < segs.length; ++i) {
            const s = segs[i];
            const cmd = s[0];
            if (cmd === "M") { ctx.moveTo(s[1], s[2]); started = true; }
            else if (cmd === "L") { ctx.lineTo(s[1], s[2]); }
            else if (cmd === "A") { ctx.arc(s[1], s[2], s[3], s[4], s[5], s[6]); }
            else if (cmd === "C") { ctx.bezierCurveTo(s[1], s[2], s[3], s[4], s[5], s[6]); }
            else if (cmd === "Z") { if (started) { ctx.closePath(); started = false; } }
        }
        ctx.stroke();

        if (name === "palette") {   // three paint dabs on the palette
            const dabs = [[8.5, 10.1], [12.1, 7.9], [15.5, 10.3]];
            for (let d = 0; d < dabs.length; ++d) {
                ctx.beginPath();
                ctx.arc(dabs[d][0], dabs[d][1], 1.2, 0, 6.283);
                ctx.fill();
            }
        } else if (name === "info") {   // dot above the stem
            ctx.beginPath();
            ctx.arc(12.0, 7.9, 1.15, 0, 6.283);
            ctx.fill();
        }
        ctx.restore();
    }
}