#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR
#include <QColor>
#include <QList>
#include <QStack>
#include <QWidget>
#include "Common.h"

// 全屏透明置顶批注层
class Overlay : public QWidget {
    Q_OBJECT
    Q_PROPERTY(qreal inkOpacity READ inkOpacity WRITE setInkOpacity)
public:
    explicit Overlay(QWidget *parent = nullptr);
    ~Overlay() override;

    // 清屏时旧墨迹的淡出透明度（供属性动画驱动）
    qreal inkOpacity() const { return m_inkOpacity; }
    void setInkOpacity(qreal v) { m_inkOpacity = v; update(); }

    void setTool(Tool t);
    Tool tool() const { return m_tool; }
    bool isAnnotating() const { return m_tool != Tool::Cursor; }

    QColor color() const { return m_color; }
    void setColor(const QColor &c) {
        m_color = c;
        if (m_tool == Tool::Pen || m_tool == Tool::Highlighter) updateCursor();
    }
    qreal penWidth() const { return m_width; }
    void setPenWidth(qreal w) { m_width = qBound(1.0, w, 60.0); }

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    int strokeCount() const { return m_strokes.size(); }

public slots:
    void undo();
    void redo();
    void clear();

signals:
    void changed();              // 笔画栈或工具状态变化（刷新撤销/重做按钮）
    void toolRequested(Tool t);  // Esc 请求切回鼠标模式
    void toggleRequested();      // 全局热键 Ctrl+Alt+D
    void pageFlipRequested(int delta);  // 放映翻页：+1 下一页 / -1 上一页

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;

private:
    enum ActionType { Add, Remove, Clear };
    struct Action {
        int type = Add;
        QList<Stroke> strokes;
        QList<int> indices;
    };

    void applyAction(const Action &a, bool isUndo);
    void setInputPassthrough(bool on);
    void drawStroke(QPainter &p, const Stroke &s) const;
    void eraseAt(const QPointF &pos);
    void updateCursor();

    Tool m_tool = Tool::Cursor;
    QColor m_color = QColor("#FF3B30");
    qreal m_width = 4.0;
    qreal m_hlWidth = 24.0;
    qreal m_eraserRadius = 14.0;

    QList<Stroke> m_strokes;
    QList<Stroke> m_fading;      // 清屏时正在淡出的旧墨迹
    qreal m_inkOpacity = 1.0;
    QStack<Action> m_undo, m_redo;

    Stroke m_current;
    bool m_drawing = false;
    bool m_erasing = false;
    QPointF m_lastErasePos;
    QList<Stroke> m_pendingEraseStrokes;
    QList<int> m_pendingEraseIndices;
};
