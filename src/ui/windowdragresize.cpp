#include "windowdragresize.h"

#include <QMouseEvent>
#include <QWidget>

WindowDragResize::WindowDragResize(QWidget* window, QWidget* handle, Constraint constrainDrag)
    : QObject(window)
    , m_window(window)
    , m_handle(handle)
    , m_constrain(std::move(constrainDrag))
{
    m_window->setMouseTracking(true);   // cursor updates without a button held
    m_window->installEventFilter(this);
}

bool WindowDragResize::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_window)
        return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress:   return press(static_cast<QMouseEvent*>(event));
    case QEvent::MouseMove:          return move(static_cast<QMouseEvent*>(event));
    case QEvent::MouseButtonRelease: return release();
    default:                         return false;
    }
}

WindowDragResize::Edge WindowDragResize::edgeAt(QPoint p) const
{
    const QRect r = m_window->rect();
    const bool onL = p.x() <= kMargin;
    const bool onR = p.x() >= r.width()  - kMargin;
    const bool onT = p.y() <= kMargin;
    const bool onB = p.y() >= r.height() - kMargin;
    if (onT && onL) return Edge::TopLeft;
    if (onT && onR) return Edge::TopRight;
    if (onB && onL) return Edge::BottomLeft;
    if (onB && onR) return Edge::BottomRight;
    if (onL)        return Edge::Left;
    if (onR)        return Edge::Right;
    if (onT)        return Edge::Top;
    if (onB)        return Edge::Bottom;
    return Edge::None;
}

Qt::CursorShape WindowDragResize::cursorFor(Edge e)
{
    switch (e) {
    case Edge::Left:     case Edge::Right:       return Qt::SizeHorCursor;
    case Edge::Top:      case Edge::Bottom:      return Qt::SizeVerCursor;
    case Edge::TopLeft:  case Edge::BottomRight: return Qt::SizeFDiagCursor;
    case Edge::TopRight: case Edge::BottomLeft:  return Qt::SizeBDiagCursor;
    case Edge::None:                             return Qt::ArrowCursor;
    }
    return Qt::ArrowCursor;
}

bool WindowDragResize::press(QMouseEvent* ev)
{
    if (ev->button() != Qt::LeftButton)
        return false;

    const QPoint global = ev->globalPosition().toPoint();
    const Edge edge = edgeAt(ev->pos());
    if (edge != Edge::None) {
        m_edge           = edge;
        m_resizeStart    = global;
        m_resizeGeometry = m_window->frameGeometry();
        return true;
    }
    if (m_handle && m_handle->geometry().contains(ev->pos())) {
        m_dragging   = true;
        m_dragOffset = global - m_window->frameGeometry().topLeft();
        return true;
    }
    return false;
}

bool WindowDragResize::move(QMouseEvent* ev)
{
    const QPoint global = ev->globalPosition().toPoint();

    if (m_edge != Edge::None) {
        const QPoint d = global - m_resizeStart;
        QRect geo = m_resizeGeometry;
        switch (m_edge) {
        case Edge::Left:        geo.setLeft(geo.left() + d.x());               break;
        case Edge::Right:       geo.setRight(geo.right() + d.x());             break;
        case Edge::Top:         geo.setTop(geo.top() + d.y());                 break;
        case Edge::Bottom:      geo.setBottom(geo.bottom() + d.y());           break;
        case Edge::TopLeft:     geo.setTopLeft(geo.topLeft() + d);             break;
        case Edge::TopRight:    geo.setTopRight(geo.topRight() + d);           break;
        case Edge::BottomLeft:  geo.setBottomLeft(geo.bottomLeft() + d);       break;
        case Edge::BottomRight: geo.setBottomRight(geo.bottomRight() + d);     break;
        case Edge::None:                                                       break;
        }
        m_window->setGeometry(geo.normalized());
        return true;
    }

    if (m_dragging) {
        const QPoint to = global - m_dragOffset;
        m_window->move(m_constrain ? m_constrain(to) : to);
        return true;
    }

    // Hover: show which edges can be dragged.
    m_window->setCursor(cursorFor(edgeAt(ev->pos())));
    return false;
}

bool WindowDragResize::release()
{
    const bool wasActive = m_dragging || m_edge != Edge::None;
    m_edge     = Edge::None;
    m_dragging = false;
    emit released();
    return wasActive;
}
