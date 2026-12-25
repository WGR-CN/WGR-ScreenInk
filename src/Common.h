#pragma once
// WGR - Writing Glass Realtime (屏幕批注软件)
// 开发者：WGR | 许可证：GPL-3.0-or-later
#include <QColor>
#include <QLineF>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QVector>

// 工具类型（工具栏与批注层共用）
enum class Tool { Cursor, Pen, Highlighter, Eraser };

// 一条笔画（画笔或荧光笔）
//
// P1 增量路径设计（与全量算法逐元素一致）：
//   全量 path() 的元素序列（n=点数，n>=2）为
//     Move(p0) + Quad(p[i], mid(i,i+1)) for i=1..n-2 + Line(p[n-1])
//   其中前缀 Prefix_n = Move(p0) + 全部 Quad（不含尾段 Line）。
//   追加新点时只需把上一尾点转正：Prefix += Quad(p[n-1], mid(n-1,n))，
//   O(1) 追加；完整路径 Full = Prefix 拷贝 + Line(新尾点)（QPainterPath
//   不支持替换末元素，Full 失效后重建为 O(n) 纯内存拷贝，无曲线数学计算）。
//   bounds 用逐点 united 增量维护（与全量同序同表达式，结果位级一致）。
struct Stroke {
    enum Kind { Pen, Highlighter } kind = Pen;
    QColor color;
    qreal width = 3.0;
    QVector<QPointF> points;

    // 追加点：O(1)——冻结前缀转正 + 包围盒 united；完整路径缓存惰性重建
    void appendPoint(const QPointF &pt) {
        points.append(pt);
        const int n = points.size();
        if (n == 1) {
            m_prefixPath = QPainterPath();
            m_prefixPath.moveTo(pt);
        } else if (n >= 3) {
            // 转正上一尾段：全量前缀的第 (n-2) 个 Quad = Quad(p[n-2], mid(n-2,n-1))，
            // 控制点为旧尾点、终点为旧尾点与新点的中点
            m_prefixPath.quadTo(points[n - 2], (points[n - 2] + pt) / 2.0);
        }
        // n == 2：前缀保持 Move(p0)，完整路径 = Move(p0) + Line(p1)（与全量一致）
        m_fullValid = false;
        const QRectF c(pt, QSizeF(1, 1));
        m_boundsRaw = m_boundsRaw.isNull() ? c : m_boundsRaw.united(c);
        m_boundsValid = false;
        m_outlineValid = false;   // 荧光笔轮廓缓存随点集失效
    }

    // 平滑路径（增量缓存）：以中点为锚点的二次贝塞尔
    QPainterPath path() const {
        if (m_fullValid) return m_full;
        const int n = points.size();
        if (n == 0) {
            m_full = QPainterPath();
        } else if (n == 1) {
            // 单点特例：小圆点线段（与全量算法逐元素一致）
            QPainterPath p;
            p.moveTo(points.first());
            p.lineTo(points.first());
            p.lineTo(points.first() + QPointF(0.1, 0.0));
            m_full = p;
        } else {
            // n >= 2：冻结前缀（COW 浅拷贝）+ 动态尾段
            QPainterPath p = m_prefixPath;
            p.lineTo(points.last());
            m_full = p;
        }
        m_fullValid = true;
        return m_full;
    }

    // 全量参考实现（P1 一致性测试对照，勿删除）
    QPainterPath pathFromScratch() const {
        QPainterPath p;
        if (points.isEmpty()) return p;
        p.moveTo(points.first());
        if (points.size() < 3) {
            p.lineTo(points.last());
            if (points.size() == 1) p.lineTo(points.first() + QPointF(0.1, 0.0));
        } else {
            for (int i = 1; i < points.size() - 1; ++i) {
                const QPointF mid = (points[i] + points[i + 1]) / 2.0;
                p.quadTo(points[i], mid);
            }
            p.lineTo(points.last());
        }
        return p;
    }

    // 荧光笔描边轮廓缓存（P2）：QPainterPathStroker 结果惰性缓存。
    // 仅荧光笔绘制路径调用；普通画笔不触碰（零额外开销）。
    // 几何与颜色无关（颜色/透明度在填充时设置），width 变化时自动重建。
    // 追加新点、拷贝、撤销/重做/翻页桶均为值语义整体拷贝，不会引用错位缓存。
    QPainterPath outline() const {
        if (m_outlineValid && m_outlineWidth == width) return m_outline;
        QPainterPathStroker stroker;
        stroker.setWidth(width);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        m_outline = stroker.createStroke(path());
        m_outlineWidth = width;
        m_outlineValid = true;
        return m_outline;
    }

    // 全量参考实现（P2 一致性测试对照，勿删除）：现算 stroker + 全量路径
    QPainterPath outlineFromScratch() const {
        QPainterPathStroker stroker;
        stroker.setWidth(width);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        return stroker.createStroke(pathFromScratch());
    }

    // 含笔宽的包围盒（O(1) 读：增量 united + margin 膨胀）
    QRectF bounds() const {
        if (m_boundsValid) return m_bounds;
        const qreal m = width / 2 + 2;
        m_bounds = m_boundsRaw.adjusted(-m, -m, m, m);
        m_boundsValid = true;
        return m_bounds;
    }

    // 全量参考实现（P1 一致性测试对照，勿删除）
    QRectF boundsFromScratch() const {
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

private:
    // 书写路径/包围盒缓存：mutable 使 const 绘制路径内也能惰性重建。
    // m_prefixPath：冻结前缀（Move + 全部 Quad，不含尾段 Line），appendPoint O(1) 转正；
    // m_full：完整路径缓存（= 前缀 + 尾段 Line），appendPoint 后惰性重建；
    // m_boundsRaw：未加 margin 的原始包围盒，appendPoint 逐点 united 增量维护。
    mutable QPainterPath m_prefixPath;
    mutable QPainterPath m_full;
    mutable bool m_fullValid = false;
    mutable QRectF m_boundsRaw;
    mutable QRectF m_bounds;
    mutable bool m_boundsValid = false;
    mutable QPainterPath m_outline;
    mutable qreal m_outlineWidth = 0.0;
    mutable bool m_outlineValid = false;
};
