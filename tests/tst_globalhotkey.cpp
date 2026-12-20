#include <QtTest>
#include <QGuiApplication>
#include <QKeySequence>

#include "globalhotkey.h"

// GlobalHotkey's key mapping on the platform the test runs on (each CI OS runs
// it), and the refusals that never reach the OS.  Nothing here registers a
// real hotkey: whether the OS grants one depends on the machine.  Runs on the
// offscreen platform (see main()).

class GlobalHotkeyTest : public QObject
{
    Q_OBJECT

private slots:
    void emptySequenceClears();
    void commonKeysCanBeMapped_data();
    void commonKeysCanBeMapped();
    void unmappableKeyIsRefused();
    void onlyTheFirstChordCounts();
#ifdef Q_OS_MACOS
    void ctrlIsCommandOnTheMac();
#endif
};

void GlobalHotkeyTest::emptySequenceClears()
{
    GlobalHotkey hotkey;
    QVERIFY(GlobalHotkey::supportsKey(QKeySequence()));
    QVERIFY(hotkey.setShortcut(QKeySequence()));
    QVERIFY(hotkey.shortcut().isEmpty());
}

void GlobalHotkeyTest::commonKeysCanBeMapped_data()
{
    QTest::addColumn<int>("key");
    const QList<int> keys = {
        Qt::Key_A, Qt::Key_D, Qt::Key_Z, Qt::Key_0, Qt::Key_9,
        Qt::Key_F1, Qt::Key_F9, Qt::Key_F12,
        Qt::Key_Space, Qt::Key_Escape, Qt::Key_Tab, Qt::Key_Return,
        Qt::Key_Backspace, Qt::Key_Delete, Qt::Key_Insert,
        Qt::Key_Home, Qt::Key_End, Qt::Key_PageUp, Qt::Key_PageDown,
        Qt::Key_Left, Qt::Key_Up, Qt::Key_Right, Qt::Key_Down,
        Qt::Key_Comma, Qt::Key_Period, Qt::Key_Slash, Qt::Key_Semicolon,
        Qt::Key_Minus, Qt::Key_Equal, Qt::Key_BracketLeft, Qt::Key_BracketRight,
    };
    for (int key : keys)
        QTest::newRow(qPrintable(QKeySequence(key).toString())) << key;
}

void GlobalHotkeyTest::commonKeysCanBeMapped()
{
    QFETCH(int, key);
    QVERIFY(GlobalHotkey::supportsKey(QKeySequence(Qt::CTRL | Qt::ALT | key)));
}

void GlobalHotkeyTest::unmappableKeyIsRefused()
{
    const QKeySequence seq(Qt::CTRL | Qt::Key_LaunchMail);   // no such key to register
    QVERIFY(!GlobalHotkey::supportsKey(seq));

    GlobalHotkey hotkey;
    QVERIFY(!hotkey.setShortcut(seq));   // refused before the OS is asked
}

void GlobalHotkeyTest::onlyTheFirstChordCounts()
{
    // The second chord is ignored, mappable or not.
    QVERIFY(GlobalHotkey::supportsKey(QKeySequence(Qt::CTRL | Qt::Key_D, QKeyCombination(Qt::Key_LaunchMail))));
    QVERIFY(!GlobalHotkey::supportsKey(QKeySequence(QKeyCombination(Qt::Key_LaunchMail), Qt::CTRL | Qt::Key_D)));
}

#ifdef Q_OS_MACOS
// What the macOS backend relies on: Qt's Ctrl is the ⌘ key and Meta the ⌃
// key, so the hotkey Settings shows as ⌘⌥D is registered as Command+Option+D.
void GlobalHotkeyTest::ctrlIsCommandOnTheMac()
{
    QVERIFY(QKeySequence(Qt::CTRL | Qt::Key_D).toString(QKeySequence::NativeText)
                .contains(QChar(0x2318)));   // ⌘
    QVERIFY(QKeySequence(Qt::META | Qt::Key_D).toString(QKeySequence::NativeText)
                .contains(QChar(0x2303)));   // ⌃
}
#endif

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    GlobalHotkeyTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_globalhotkey.moc"
