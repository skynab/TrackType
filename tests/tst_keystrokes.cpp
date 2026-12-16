#include <QtTest>
#include "keystrokes.h"

// Backspace/Left-arrow counts and key-event chunks are per user-visible
// character, never per UTF-16 code unit.
class KeystrokesTest : public QObject
{
    Q_OBJECT

private slots:
    void countPlainText();
    void countNonBmpIsOnePress();
    void countCombiningSequenceIsOnePress();
    void chunksShortTextIsWhole();
    void chunksRespectLimit();
    void chunksNeverSplitSurrogatePair();
    void chunksKeepOversizedClusterWhole();
};

namespace {
const QString kGrin = QString::fromUtf8("\xF0\x9F\x98\x80");   // U+1F600, 2 UTF-16 units
const QString kEAcute = QStringLiteral("e") + QChar(0x0301);   // e + combining acute
} // namespace

void KeystrokesTest::countPlainText()
{
    QCOMPARE(Keystrokes::count(QString()), 0);
    QCOMPARE(Keystrokes::count(QStringLiteral("Hello")), 5);
    QCOMPARE(Keystrokes::count(QStringLiteral("a\nb")), 3);
}

void KeystrokesTest::countNonBmpIsOnePress()
{
    QCOMPARE(kGrin.size(), 2);
    QCOMPARE(Keystrokes::count(kGrin), 1);
    QCOMPARE(Keystrokes::count(QStringLiteral("hi ") + kGrin), 4);
}

void KeystrokesTest::countCombiningSequenceIsOnePress()
{
    QCOMPARE(Keystrokes::count(QStringLiteral("caf") + kEAcute), 4);
}

void KeystrokesTest::chunksShortTextIsWhole()
{
    QCOMPARE(Keystrokes::chunks(QString(), 20), QStringList{});
    QCOMPARE(Keystrokes::chunks(QStringLiteral("short"), 20), QStringList{"short"});
}

void KeystrokesTest::chunksRespectLimit()
{
    const QString text = QStringLiteral("abcdefghijklmnopqrstuvwxyz0123456789");
    const QStringList pieces = Keystrokes::chunks(text, 20);
    QCOMPARE(pieces.join(QString()), text);
    QCOMPARE(pieces.size(), 2);
    for (const QString& p : pieces)
        QVERIFY(p.size() <= 20);
}

void KeystrokesTest::chunksNeverSplitSurrogatePair()
{
    // 19 ASCII letters then an emoji: the emoji would straddle unit 20.
    const QString text = QString(19, QLatin1Char('a')) + kGrin + QStringLiteral("b");
    const QStringList pieces = Keystrokes::chunks(text, 20);
    QCOMPARE(pieces.join(QString()), text);
    QCOMPARE(pieces.first(), QString(19, QLatin1Char('a')));
    QCOMPARE(pieces.at(1), kGrin + QStringLiteral("b"));
    for (const QString& p : pieces)
        QVERIFY(!p.isEmpty() && !p.front().isLowSurrogate() && !p.back().isHighSurrogate());
}

void KeystrokesTest::chunksKeepOversizedClusterWhole()
{
    const QString text = QStringLiteral("ab") + kEAcute + QStringLiteral("cd");
    const QStringList pieces = Keystrokes::chunks(text, 1);
    QCOMPARE(pieces, (QStringList{"a", "b", kEAcute, "c", "d"}));
}

QTEST_APPLESS_MAIN(KeystrokesTest)
#include "tst_keystrokes.moc"
