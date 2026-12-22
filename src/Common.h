#pragma once
// WGR - Writing Glass Realtime (屏幕批注软件)
// 开发者：WGR | 许可证：GPL-3.0-or-later
#include <QColor>
#include <QLineF>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QVector>

// 工具类型（工具栏与批注层共用）
enum class Tool { Cursor, Pen, Highlighter, Eraser };

// 一条笔画（画笔或荧光笔）
struct Stroke {
    enum Kind { Pen, Highlighter } kind = Pen;
    QColor color;
    qreal width = 3.0;
    QVector<QPointF> points;

    // 平滑路径：以中点为锚点的二次贝塞尔
    QPainterPath path() const {
        QPainterPath p;
        if (points.isEmpty()) return p;
        p.moveTo(points.first());
        if (points.size() < 3) {
            p.lineTo(points.last());
            if (points.size() == 1) p.lineTo(points.first() + QPointF(0.1, 0.0));
            return p;
        }
        for (int i = 1; i < points.size() - 1; ++i) {
            const QPointF mid = (points[i] + points[i + 1]) / 2.0;
            p.quadTo(points[i], mid);
        }
        p.lineTo(points.last());
        return p;
    }

    // 含笔宽的包围盒（用于局部刷新）
    QRectF bounds() const {
        QRectF r;
        for (const QPointF &pt : points) {
            const QRectF c(pt, QSizeF(1, 1));
            r = r.isNull() ? c : r.united(c);
        }
        const qreal m = width / 2 + 2;
        return r.adjusted(-m, -m, m, m);
    }

    // 橡皮擦命中检测：点 pos 到笔画任一线段的距离 <= radius + width/2
    bool hit(const QPointF &pos, qreal radius) const {
        if (points.isEmpty()) return false;
        const qreal r = radius + width / 2;
        if (points.size() == 1) return QLineF(pos, points.first()).length() <= r;
        for (int i = 1; i < points.size(); ++i) {
            const QPointF a = points[i - 1], b = points[i];
            const QPointF ab = b - a;
            const qreal l2 = ab.x() * ab.x() + ab.y() * ab.y();
            qreal t = l2 > 1e-9 ? (((pos.x() - a.x()) * ab.x() + (pos.y() - a.y()) * ab.y()) / l2) : 0.0;
            t = qBound(0.0, t, 1.0);
            const QPointF proj(a.x() + t * ab.x(), a.y() + t * ab.y());
            if (QLineF(pos, proj).length() <= r) return true;
        }
        return false;
    }
};
