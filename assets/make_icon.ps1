$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$code = @"
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
public static class LumaInkIconGen {
    static GraphicsPath RoundRect(RectangleF r, float rad) {
        float d = rad * 2f;
        var p = new GraphicsPath();
        p.AddArc(r.X, r.Y, d, d, 180, 90);
        p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }
    public static void Make(string icoPath, string pngPath) {
        int S = 256;
        using (var bmp = new Bitmap(S, S, PixelFormat.Format32bppArgb))
        using (var g = Graphics.FromImage(bmp)) {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.Clear(Color.Transparent);
            float k = S / 64f;
            var tile = new RectangleF(4*k, 4*k, 56*k, 56*k);
            using (var bg = new LinearGradientBrush(new PointF(4*k, 4*k), new PointF(60*k, 60*k), Color.FromArgb(46,230,214), Color.FromArgb(59,91,255))) {
                var c = new ColorBlend(3);
                c.Colors = new Color[] { Color.FromArgb(46,230,214), Color.FromArgb(14,165,233), Color.FromArgb(59,91,255) };
                c.Positions = new float[] { 0f, 0.45f, 1f };
                bg.InterpolationColors = c;
                using (var path = RoundRect(tile, 15*k)) g.FillPath(bg, path);
            }
            using (var clip = RoundRect(tile, 15*k)) {
                g.SetClip(clip);
                using (var sheen = new LinearGradientBrush(new PointF(0, 4*k), new PointF(0, 34*k), Color.FromArgb(86,255,255,255), Color.FromArgb(0,255,255,255))) {
                    g.FillRectangle(sheen, new RectangleF(4*k, 4*k, 56*k, 30*k));
                }
                g.ResetClip();
            }
            using (var rimPen = new Pen(Color.FromArgb(72,255,255,255), 1.2f*k)) {
                using (var rp = RoundRect(new RectangleF(4.8f*k, 4.8f*k, 54.4f*k, 54.4f*k), 14.2f*k)) g.DrawPath(rimPen, rp);
            }
            using (var halo = new SolidBrush(Color.FromArgb(60,255,255,255))) g.FillEllipse(halo, (44f-6f)*k, (21f-6f)*k, 12f*k, 12f*k);
            using (var pen = new Pen(Color.FromArgb(250,255,255,255), 7f*k)) {
                pen.StartCap = LineCap.Round; pen.EndCap = LineCap.Round; pen.LineJoin = LineJoin.Round;
                var pts = new PointF[] {
                    new PointF(21f*k, 16f*k), new PointF(21f*k, 40f*k),
                    new PointF(23.2f*k, 44.2f*k), new PointF(27f*k, 46f*k), new PointF(43f*k, 44f*k)
                };
                g.DrawCurve(pen, pts, 0.35f);
            }
            using (var b = new SolidBrush(Color.FromArgb(248,255,255,255))) g.FillEllipse(b, (44f-3.3f)*k, (21f-3.3f)*k, 6.6f*k, 6.6f*k);
            bmp.Save(pngPath, ImageFormat.Png);
            using (var ms = new MemoryStream()) {
                bmp.Save(ms, ImageFormat.Png);
                byte[] png = ms.ToArray();
                using (var fs = File.Create(icoPath)) {
                    using (var bw = new BinaryWriter(fs)) {
                        bw.Write((ushort)0); bw.Write((ushort)1); bw.Write((ushort)1);
                        bw.Write((byte)0); bw.Write((byte)0); bw.Write((byte)0); bw.Write((byte)0);
                        bw.Write((ushort)1); bw.Write((ushort)32);
                        bw.Write((uint)png.Length); bw.Write((uint)22);
                        bw.Write(png);
                    }
                }
            }
        }
    }
}
"@
Add-Type -TypeDefinition $code -ReferencedAssemblies System.Drawing
[LumaInkIconGen]::Make((Join-Path $PSScriptRoot 'lumaink.ico'), (Join-Path $PSScriptRoot 'lumaink-256.png'))
