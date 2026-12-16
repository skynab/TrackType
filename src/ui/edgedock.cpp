#include "edgedock.h"

#include <QCursor>
#include <QEasingCurve>
#include <QGuiApplication>
#include <QPropertyAnimation>
#include <QScreen>
#include <QTimer>
#include <QWidget>

namespace {
constexpr int kPeekPx      = 8;     // pixels left showing when slid away
constexpr int kHideDelayMs = 800;   // cursor away this long → slide away
constexpr int kPollMs      = 80;    // cursor check interval
constexpr int kSlideMs     = 180;   // slide animation duration

QRect screenArea()
{
    return QGuiApplication::primaryScreen()->availableGeometry();
}
} // namespace

EdgeDock::EdgeDock(QWidget* window)
    : QObject(window)
    , m_window(window)
{
    m_poll = new QTimer(this);
    connect(m_poll, &QTimer::timeout, this, &EdgeDock::poll);

    m_anim = new QPropertyAnimation(window, "pos", this);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    m_anim->setDuration(kSlideMs);
}

void EdgeDock::setLock(EdgeLock edge, bool autoHide)
{
    m_poll->stop();
    m_anim->stop();
    m_lock   = edge;
    m_shown  = true;
    m_awayMs = 0;
    if (m_lock == EdgeLock::None)
        return;

    const QRect area = screenArea();
    m_window->move(shownX(), qBound(area.top(), m_window->y(),
                                    area.bottom() - m_window->height()));
    if (autoHide)
        m_poll->start(kPollMs);
}

void EdgeDock::showFully()
{
    if (m_lock == EdgeLock::None)
        return;
    m_anim->stop();
    if (m_window->x() != shownX())
        m_window->move(shownX(), m_window->y());
    m_shown  = true;
    m_awayMs = 0;
}

QPoint EdgeDock::constrainDrag(QPoint pos) const
{
    if (m_lock != EdgeLock::None)
        pos.setX(shownX());
    return pos;
}

int EdgeDock::shownX() const
{
    const QRect area = screenArea();
    return m_lock == EdgeLock::Left ? area.left()
                                    : area.right() - m_window->width() + 1;
}

int EdgeDock::hiddenX() const
{
    const QRect area = screenArea();
    return m_lock == EdgeLock::Left ? area.left() - m_window->width() + kPeekPx
                                    : area.right() - kPeekPx + 1;
}

bool EdgeDock::cursorInSliver(QPoint cursor) const
{
    const QRect area = screenArea();
    const bool atEdge = m_lock == EdgeLock::Left
        ? cursor.x() <= area.left() + kPeekPx - 1
        : cursor.x() >= area.right() - kPeekPx + 1;
    return atEdge && cursor.y() >= m_window->y()
                  && cursor.y() <  m_window->y() + m_window->height();
}

void EdgeDock::poll()
{
    if (!m_window->isVisible()) {
        // Hidden to the tray: when it comes back, it starts fully shown.
        m_shown  = true;
        m_awayMs = 0;
        return;
    }
    if (m_lock == EdgeLock::None)
        return;

    const QPoint cursor = QCursor::pos();
    if (m_shown) {
        if (m_window->geometry().contains(cursor)) {
            m_awayMs = 0;
        } else if ((m_awayMs += kPollMs) >= kHideDelayMs) {
            m_shown  = false;
            m_awayMs = 0;
            slideTo(QPoint(hiddenX(), m_window->y()));
        }
    } else if (cursorInSliver(cursor)) {
        m_shown  = true;
        m_awayMs = 0;
        slideTo(QPoint(shownX(), m_window->y()));
    }
}

void EdgeDock::slideTo(QPoint target)
{
    m_anim->stop();
    m_anim->setStartValue(m_window->pos());
    m_anim->setEndValue(target);
    m_anim->start();
}
