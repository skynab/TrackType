#include <QtTest>
#include <QApplication>
#include <QCursor>
#include <QScreen>
#include <QWidget>

#include "edgedock.h"

// EdgeDock on the offscreen platform (forced in main() below), whose primary
// screen is a fixed rectangle and whose cursor can be put anywhere: where a
// docked window goes and may be dragged, and its sliding away and back.

namespace {

QRect area()
{
    return QGuiApplication::primaryScreen()->availableGeometry();
}

constexpr int kPeekPx = 8;   // what stays showing when slid away (edgedock.cpp)

} // namespace

class EdgeDockTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void leftEdge();
    void rightEdgeKeepsTheWindowOnScreen();
    void noLockLeavesTheWindowAlone();
    void dockedWindowIsDraggedOnlyUpAndDown();
    void slidesAwayWhenTheCursorLeavesAndBackAtTheSliver();
    void showFullyBringsItBackAtOnce();
    void withoutAutoHideItStays();

private:
    QWidget*  m_window = nullptr;
    EdgeDock* m_dock   = nullptr;
};

void EdgeDockTest::init()
{
    m_window = new QWidget(nullptr, Qt::FramelessWindowHint);
    m_window->resize(200, 40);
    m_window->move(area().center());
    m_window->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_window));
    m_dock = new EdgeDock(m_window);   // owned by the window
    QCursor::setPos(m_window->geometry().center());
}

void EdgeDockTest::cleanup()
{
    delete m_window;
    m_window = nullptr;
    m_dock   = nullptr;
}

void EdgeDockTest::leftEdge()
{
    const int y = m_window->y();
    m_dock->setLock(EdgeLock::Left, false);
    QCOMPARE(m_window->pos(), QPoint(area().left(), y));
}

void EdgeDockTest::rightEdgeKeepsTheWindowOnScreen()
{
    m_window->move(area().center().x(), area().bottom() + 100);   // below the screen
    m_dock->setLock(EdgeLock::Right, false);
    QCOMPARE(m_window->x(), area().right() - m_window->width() + 1);
    QCOMPARE(m_window->y(), area().bottom() - m_window->height());
}

void EdgeDockTest::noLockLeavesTheWindowAlone()
{
    const QPoint before = m_window->pos();
    m_dock->setLock(EdgeLock::None, true);
    QCOMPARE(m_window->pos(), before);
    QCOMPARE(m_dock->constrainDrag(QPoint(5, 7)), QPoint(5, 7));
}

void EdgeDockTest::dockedWindowIsDraggedOnlyUpAndDown()
{
    m_dock->setLock(EdgeLock::Left, false);
    QCOMPARE(m_dock->constrainDrag(QPoint(300, 120)), QPoint(area().left(), 120));
    m_dock->setLock(EdgeLock::Right, false);
    QCOMPARE(m_dock->constrainDrag(QPoint(10, 50)),
             QPoint(area().right() - m_window->width() + 1, 50));
}

void EdgeDockTest::slidesAwayWhenTheCursorLeavesAndBackAtTheSliver()
{
    m_dock->setLock(EdgeLock::Left, true);
    const int shownX  = area().left();
    const int hiddenX = area().left() - m_window->width() + kPeekPx;

    // The cursor over the window keeps it out.
    QCursor::setPos(m_window->geometry().center());
    QTest::qWait(1200);
    QCOMPARE(m_window->x(), shownX);

    // Away from it for a moment: it slides off, leaving the sliver.
    QCursor::setPos(area().center() + QPoint(200, 0));
    QTRY_COMPARE_WITH_TIMEOUT(m_window->x(), hiddenX, 3000);

    // Touching the sliver brings it back.
    QCursor::setPos(QPoint(area().left() + 2, m_window->y() + m_window->height() / 2));
    QTRY_COMPARE_WITH_TIMEOUT(m_window->x(), shownX, 3000);
}

void EdgeDockTest::showFullyBringsItBackAtOnce()
{
    m_dock->setLock(EdgeLock::Right, true);
    QCursor::setPos(area().center() - QPoint(200, 0));
    const int hiddenX = area().right() - kPeekPx + 1;
    QTRY_COMPARE_WITH_TIMEOUT(m_window->x(), hiddenX, 3000);

    m_dock->showFully();
    QCOMPARE(m_window->x(), area().right() - m_window->width() + 1);
}

void EdgeDockTest::withoutAutoHideItStays()
{
    m_dock->setLock(EdgeLock::Left, false);
    QCursor::setPos(area().center() + QPoint(200, 0));
    QTest::qWait(1200);
    QCOMPARE(m_window->x(), area().left());
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    EdgeDockTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_edgedock.moc"
