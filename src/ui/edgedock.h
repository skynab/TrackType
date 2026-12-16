#pragma once

#include <QObject>
#include <QPoint>

#include "appsettings.h"   // EdgeLock

QT_BEGIN_NAMESPACE
class QPropertyAnimation;
class QTimer;
class QWidget;
QT_END_NAMESPACE

// Keeps a window against the left or right edge of the primary screen and,
// optionally, slides it almost off screen once the cursor has been away from
// it for a moment.  A sliver stays visible; touching it slides the window back.
class EdgeDock : public QObject
{
    Q_OBJECT
public:
    // `window` is docked, and also owns this object.
    explicit EdgeDock(QWidget* window);

    // Dock to `edge` (EdgeLock::None releases the window), sliding away when
    // idle if `autoHide`.  Moves the window to the edge at once.
    void setLock(EdgeLock edge, bool autoHide);

    // The window was just shown: put it fully on screen, never half hidden.
    void showFully();

    // Where dragging the window to `pos` should put it: while docked, only
    // up and down.
    QPoint constrainDrag(QPoint pos) const;

private:
    void poll();
    void slideTo(QPoint target);
    int  shownX() const;    // window x when fully on screen at the edge
    int  hiddenX() const;   // window x when only the sliver shows
    bool cursorInSliver(QPoint cursor) const;

    QWidget*            m_window;
    EdgeLock            m_lock     = EdgeLock::None;
    QTimer*             m_poll     = nullptr;
    QPropertyAnimation* m_anim     = nullptr;
    bool                m_shown    = true;
    int                 m_awayMs   = 0;   // how long the cursor has been off the window
};
