#include <QtTest>
#include "wer.h"

// Unit tests for the WER scorer used by the dictation eval (tst_dictationeval).
class WerTest : public QObject
{
    Q_OBJECT

private slots:
    void normalizesCaseAndPunctuation();
    void numberSpacingIsNotAnError();
    void compoundSpacingIsNotAnError();
    void keepsInWordApostrophes();
    void identicalTextIsZero();
    void countsSubstitution();
    void countsDeletion();
    void countsInsertion();
    void mixedEdits();
    void emptyReference();
    void emptyHypothesis();
    void corpusSumWeightsByLength();
};

void WerTest::normalizesCaseAndPunctuation()
{
    QCOMPARE(Wer::normalizeWords("  Hello, World!  New-line\tnow.  "),
             (QStringList{ "hello", "world", "new", "line", "now" }));
    const QChar emDash(0x2014);
    QCOMPARE(Wer::normalizeWords(QStringLiteral("It costs 3.5 km") + emDash + "maybe."),
             (QStringList{ "it", "costs", "3", "5", "km", "maybe" }));
}

void WerTest::numberSpacingIsNotAnError()
{
    // Whisper writes "3pm" / "14th"; spacing between a number and its unit is
    // formatting, not recognition.
    QCOMPARE(Wer::normalizeWords("3pm on the 14th"),
             (QStringList{ "3", "pm", "on", "the", "14", "th" }));
    QCOMPARE(Wer::score("at 3 pm", "at 3pm").errors(), 0);
    QCOMPARE(Wer::score("at 3 pm", "at 4pm").substitutions, 1);
}

void WerTest::compoundSpacingIsNotAnError()
{
    QCOMPARE(Wer::score("for the offsite", "for the off-site").errors(), 0);
    QCOMPARE(Wer::score("in the Lakeview room", "in the Lake View room").errors(), 0);
    QCOMPARE(Wer::score("the PO number is", "the PONumber is").errors(), 0);
    const Wer::Alignment a = Wer::align("in the Lakeview room", "in the Lake View room");
    QCOMPARE(a.score.referenceWords, 4);
    QCOMPARE(a.diff, QStringLiteral("in the lakeview room"));
    const Wer::Alignment b = Wer::align("the po number", "the ponumber");
    QCOMPARE(b.diff, QStringLiteral("the po number"));
    // Different words are still errors.
    QCOMPARE(Wer::score("offsite", "off sight").errors(), 2);
}

void WerTest::keepsInWordApostrophes()
{
    // Curly and straight apostrophes compare equal; quote marks are dropped.
    const QChar curly(0x2019);
    QCOMPARE(Wer::normalizeWords(QStringLiteral("Don") + curly + "t say 'never' to the dogs'"),
             (QStringList{ "don't", "say", "never", "to", "the", "dogs" }));
    QCOMPARE(Wer::score("don't", QStringLiteral("Don") + curly + "t.").errors(), 0);
}

void WerTest::identicalTextIsZero()
{
    const Wer::Score s = Wer::score("Ask not what your country can do for you.",
                                    "ask not what your country can do for you");
    QCOMPARE(s.referenceWords, 9);
    QCOMPARE(s.errors(), 0);
    QCOMPARE(s.rate(), 0.0);
}

void WerTest::countsSubstitution()
{
    const Wer::Alignment a = Wer::align("send the email now", "send the female now");
    QCOMPARE(a.score.substitutions, 1);
    QCOMPARE(a.score.deletions, 0);
    QCOMPARE(a.score.insertions, 0);
    QCOMPARE(a.score.rate(), 0.25);
    QCOMPARE(a.diff, QStringLiteral("send the [email->female] now"));
}

void WerTest::countsDeletion()
{
    // A clipped first word — the failure a late VAD onset produces.
    const Wer::Alignment a = Wer::align("hello there friend", "there friend");
    QCOMPARE(a.score.deletions, 1);
    QCOMPARE(a.score.errors(), 1);
    QCOMPARE(a.diff, QStringLiteral("[-hello] there friend"));
}

void WerTest::countsInsertion()
{
    const Wer::Alignment a = Wer::align("see you soon", "see you soon thank you");
    QCOMPARE(a.score.insertions, 2);
    QCOMPARE(a.score.errors(), 2);
    QCOMPARE(a.diff, QStringLiteral("see you soon [+thank] [+you]"));
}

void WerTest::mixedEdits()
{
    // ref: the quick brown fox jumps   hyp: a quick fox jumps high
    //  the→a (S), brown (D), high (I)
    const Wer::Score s = Wer::score("the quick brown fox jumps", "a quick fox jumps high");
    QCOMPARE(s.referenceWords, 5);
    QCOMPARE(s.substitutions, 1);
    QCOMPARE(s.deletions, 1);
    QCOMPARE(s.insertions, 1);
    QCOMPARE(s.rate(), 0.6);
}

void WerTest::emptyReference()
{
    // A silence/noise clip: any output at all is a hallucination.
    QCOMPARE(Wer::score("", "").rate(), 0.0);
    const Wer::Score s = Wer::score("", "Thank you.");
    QCOMPARE(s.insertions, 2);
    QCOMPARE(s.rate(), 1.0);
}

void WerTest::emptyHypothesis()
{
    const Wer::Score s = Wer::score("nothing was heard", "");
    QCOMPARE(s.deletions, 3);
    QCOMPARE(s.rate(), 1.0);
}

void WerTest::corpusSumWeightsByLength()
{
    Wer::Score total;
    total += Wer::score("one two three four five six seven eight nine ten",
                        "one two three four five six seven eight nine ten");
    total += Wer::score("hi", "bye");
    // Mean of per-clip rates would be 50%; corpus WER is 1 error / 11 words.
    QCOMPARE(total.referenceWords, 11);
    QCOMPARE(total.errors(), 1);
    QCOMPARE(total.rate(), 1.0 / 11.0);
}

QTEST_APPLESS_MAIN(WerTest)
#include "tst_wer.moc"
