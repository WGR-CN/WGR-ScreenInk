import QtQuick

// WGR icon set: self-drawn 24-grid stroked glyphs (1.6px, round caps).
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

    // simplified stroke geometry per glyph (polylines/arcs in 24-grid)
    // "A" uses CANVAS arc semantics: ["A", cx, cy, radius, startRad, endRad, ccw]
    function glyph(p) {
        switch (p) {
        case "pen":        return [["M", 7.5, 16.5], ["L", 16.5, 7.5],
                                   ["M", 5.5, 18.5], ["L", 7.8, 16.2], ["L", 6.2, 19.8], ["Z"],
                                   ["M", 15.5, 5.2], ["L", 18.8, 8.5]];
        case "highlighter": return [["M", 7, 15.5], ["L", 14.5, 8],
                                    ["M", 12.8, 5.8], ["L", 18.2, 11.2],
                                    ["M", 4.5, 19.5], ["L", 19.5, 19.5]];
        case "eraser":     return [["M", 6.2, 16.0], ["L", 13.6, 8.6], ["L", 15.4, 10.4],
                                   ["L", 8.0, 17.8], ["L", 6.2, 16.0], ["Z"],
                                   ["M", 13.6, 8.6], ["L", 15.4, 6.8], ["A", 15.9, 12.0, 1.8, 2.62, 3.67, false],
                                   ["L", 17.2, 12.2], ["L", 8.0, 17.8],
                                   ["M", 4.8, 20.4], ["L", 19.2, 20.4]];
        case "cursor":     return [["M", 8, 4.5], ["L", 18.2, 12.2], ["L", 13.2, 13.2], ["L", 15.4, 19], ["L", 13, 19.9], ["L", 10.8, 14.1], ["L", 8, 16], ["Z"]];
        case "undo":       return [["M", 9, 7], ["L", 5, 11], ["L", 9, 15],
                                   ["M", 5, 11], ["C", 10.5, 10.5, 14.5, 11.5, 16.5, 14.5], ["C", 17.5, 16, 18, 17.5, 18, 18.5]];
        case "redo":       return [["M", 15, 7], ["L", 19, 11], ["L", 15, 15],
                                   ["M", 19, 11], ["C", 13.5, 10.5, 9.5, 11.5, 7.5, 14.5], ["C", 6.5, 16, 6, 17.5, 6, 18.5]];
        case "clear":      return [["M", 6, 8], ["L", 18, 8],
                                   ["M", 9.5, 8], ["L", 9.5, 5.5], ["L", 14.5, 5.5], ["L", 14.5, 8],
                                   ["M", 8, 8], ["L", 9, 19.5], ["L", 15, 19.5], ["L", 16, 8],
                                   ["M", 11, 11], ["L", 11, 16.5], ["M", 13, 11], ["L", 13, 16.5]];
        case "palette":    return [["A", 12, 12, 7.9, -0.6, 3.6, false],
                                   ["A", 12, 12, 7.9, 3.9, 5.6, false]];
        case "settings":   return [["M", 12, 2.6], ["L", 12, 5.4], ["M", 12, 18.6], ["L", 12, 21.4],
                                   ["M", 2.6, 12], ["L", 5.4, 12], ["M", 18.6, 12], ["L", 21.4, 12],
                                   ["M", 5.2, 5.2], ["L", 7.2, 7.2], ["M", 16.8, 16.8], ["L", 18.8, 18.8],
                                   ["M", 18.8, 5.2], ["L", 16.8, 7.2], ["M", 7.2, 16.8], ["L", 5.2, 18.8],
                                   ["A", 12, 12, 5, 0, 6.283, false]];
        case "dots":       return [["M", 6, 12], ["L", 6.02, 12], ["M", 12, 12], ["L", 12.02, 12], ["M", 18, 12], ["L", 18.02, 12]];
        case "close":      return [["M", 6.5, 6.5], ["L", 17.5, 17.5], ["M", 17.5, 6.5], ["L", 6.5, 17.5]];
        case "check":      return [["M", 5, 12.5], ["L", 10, 17.5], ["L", 19, 7]];
        case "theme":      return [["A", 12, 12, 8, 0, 6.283, false],
                                   ["M", 12, 4], ["L", 12, 20]];
        default:           return [];
        }
    }

    onPaint: {
        const ctx = getContext("2d");
        ctx.clearRect(0, 0, 24, 24);
        ctx.strokeStyle = Qt.rgba(color.r, color.g, color.b, 1);
        ctx.fillStyle = ctx.strokeStyle;
        ctx.lineWidth = active ? 2.2 : strokeWidth;
        ctx.lineCap = "round";
        ctx.lineJoin = "round";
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
        if (name === "palette") {   // three paint dabs on the palette arc
            const dots = [[9, 9], [13.5, 7.5], [15.5, 11.5]];
            for (let d = 0; d < dots.length; ++d) {
                ctx.beginPath();
                ctx.arc(dots[d][0], dots[d][1], 1.3, 0, 6.284);
                ctx.fill();
            }
        }
        if (name === "dots") {      // round dots instead of line caps
            ctx.lineWidth = 3.2;
            ctx.stroke();
        }
    }
}
