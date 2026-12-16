#pragma once

#include <QObject>
#include <QPoint>
#include <QRect>
#include <functional>

QT_BEGIN_NAMESPACE
class QMouseEvent;
class QWidget;
QT_END_NAMESPACE

// ─────────────────────────────────────────────────────────────────────────────
//  WindowDragResize — moving and resizing a frameless window with the mouse:
//  drag its handle (the title bar) to move it, drag within kMargin of an edge
//  or corner to resize it, and the cursor shows which.
//
//  An event filter on the window, which owns it.  Mouse events the window's
//  children do not take (labels, empty space) reach it too.
// ─────────────────────────────────────────────────────────────────────────────
class WindowDragResize : public QObject
{
    Q_OBJECT
public:
    // Where a drag to a position may put the window (e.g. only up and down
    // while docked to an edge).
    using Constraint = std::function<QPoint(QPoint)>;

    WindowDragResize(QWidget* window, QWidget* handle, Constraint constrainDrag = {});

    static constexpr int kMargin = 10;   // resize zone along each edge, px

signals:
    // The mouse button came up over the window: a move or resize may have
    // just finished.
    void released();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class Edge {
        None,
        Left, Right, Top, Bottom,
        TopLeft, TopRight, BottomLeft, BottomRight
    };
    Edge edgeAt(QPoint pos) const;
    static Qt::CursorShape cursorFor(Edge edge);

    bool press(QMouseEvent* ev);
    bool move(QMouseEvent* ev);
    bool release();

    QWidget*   m_window;
    QWidget*   m_handle;
    Constraint m_constrain;

    bool   m_dragging = false;
    QPoint m_dragOffset;           // cursor − window top-left, during a drag
    Edge   m_edge = Edge::None;    // the edge being resized
    QPoint m_resizeStart;          // global cursor when the resize began
    QRect  m_resizeGeometry;       // window geometry when the resize began
};
