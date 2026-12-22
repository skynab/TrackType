#include <QtTest>

#include "fakes.h"
#include "typedtext.h"

// TypedText over a recorder that holds the window's text: what is deleted and
// what is left, also when the keys do not reach the window.
class TypedTextTest : public QObject
{
    Q_OBJECT

private slots:
    void partialsReplaceEachOtherThenTheFinal();
    void emptyCommitKeepsTheUndo();
    void undoTakesTheLivePartialToo();
    void undoWithOnlyAPartialDoesNothing();
    void failedUndoLeavesThePartialToTheFinal();
    void failedCommitCannotBeUndone();
    void movedCaretCannotBeUndone();
    void forgottenPartialIsLeftAlone();
    void countsUserVisibleCharacters();
};

void TypedTextTest::partialsReplaceEachOtherThenTheFinal()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.showPartial("Hel"), QString());
    QCOMPARE(typed.showPartial("Hello wor"), QString());
    QCOMPARE(sink.text, QStringLiteral("Hello wor"));
    QVERIFY(!typed.canUndo());
    QCOMPARE(typed.commit("Hello world.", 0), QString());
    QCOMPARE(sink.text, QStringLiteral("Hello world."));
    QVERIFY(typed.canUndo());
    QCOMPARE(typed.undo(), QString());
    QCOMPARE(sink.text, QString());
    QVERIFY(!typed.canUndo());
}

void TypedTextTest::emptyCommitKeepsTheUndo()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.commit("One.", 0), QString());
    QCOMPARE(typed.showPartial(" (cough)"), QString());
    QCOMPARE(typed.commit(QString(), 0), QString());
    QCOMPARE(sink.text, QStringLiteral("One."));
    QCOMPARE(typed.undo(), QString());
    QCOMPARE(sink.text, QString());
}

void TypedTextTest::undoTakesTheLivePartialToo()
{
    FakeSink sink;
    sink.text = QStringLiteral("Mine|");
    TypedText typed(&sink);
    QCOMPARE(typed.commit("One.", 0), QString());
    QCOMPARE(typed.showPartial(" Two"), QString());
    QCOMPARE(typed.undo(), QString());
    QCOMPARE(sink.text, QStringLiteral("Mine|"));
    QCOMPARE(typed.showPartial(" Two th"), QString());   // deletes nothing of the user's
    QCOMPARE(typed.commit(" Two three.", 0), QString());
    QCOMPARE(sink.text, QStringLiteral("Mine| Two three."));
}

void TypedTextTest::undoWithOnlyAPartialDoesNothing()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.showPartial("One"), QString());
    QCOMPARE(typed.undo(), QString());
    QCOMPARE(sink.text, QStringLiteral("One"));
}

void TypedTextTest::failedUndoLeavesThePartialToTheFinal()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.commit("One.", 0), QString());
    QCOMPARE(typed.showPartial(" Two"), QString());
    sink.refusal = QStringLiteral("refused");
    QCOMPARE(typed.undo(), sink.refusal);
    QVERIFY(!typed.canUndo());
    sink.refusal.clear();
    QCOMPARE(typed.commit(" Two.", 0), QString());
    QCOMPARE(sink.text, QStringLiteral("One. Two."));
}

void TypedTextTest::failedCommitCannotBeUndone()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.commit("One.", 0), QString());
    sink.refusal = QStringLiteral("refused");
    QCOMPARE(typed.commit(" Two.", 0), sink.refusal);
    QVERIFY(!typed.canUndo());
}

void TypedTextTest::movedCaretCannotBeUndone()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.commit("[]", 1), QString());
    QCOMPARE(sink.ops.last(), QStringLiteral("left:1"));
    QVERIFY(!typed.canUndo());
}

void TypedTextTest::forgottenPartialIsLeftAlone()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.showPartial("One"), QString());
    typed.forgetPartial();
    QCOMPARE(typed.commit(" Two.", 0), QString());
    QCOMPARE(sink.text, QStringLiteral("One Two."));
}

void TypedTextTest::countsUserVisibleCharacters()
{
    FakeSink sink;
    TypedText typed(&sink);
    QCOMPARE(typed.commit(QStringLiteral("a😀"), 0), QString());
    QCOMPARE(typed.showPartial(QStringLiteral("é😀")), QString());
    QCOMPARE(typed.undo(), QString());
    QCOMPARE(sink.ops.last(), QStringLiteral("bs:4"));
    QCOMPARE(sink.text, QString());
}

QTEST_GUILESS_MAIN(TypedTextTest)
#include "tst_typedtext.moc"
