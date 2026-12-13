#include <QtTest>
#include "nonspeechfilter.h"

// Unit tests for NonSpeechFilter: whisper's sound captions are removed, words
// are kept.
class NonSpeechFilterTest : public QObject
{
    Q_OBJECT

private slots:
    void clean_data();
    void clean();
};

void NonSpeechFilterTest::clean_data()
{
    QTest::addColumn<QString>("in");
    QTest::addColumn<QString>("out");

    // What whisper wrote for non-speech sounds in the dictation eval.
    QTest::newRow("typing")       << "(clapping)"         << "";
    QTest::newRow("hum")          << "(machine whirring)" << "";
    QTest::newRow("door")         << " (gunshot) "        << "";
    QTest::newRow("blank")        << "[BLANK_AUDIO]"      << "";
    QTest::newRow("music caps")   << "[MUSIC PLAYING]"    << "";
    QTest::newRow("sigh")         << "*sigh*"             << "";
    QTest::newRow("two captions") << "(laughs) (laughs)"  << "";
    QTest::newRow("notes")        << QString(QChar(0x266A)) + " " + QChar(0x266A) << "";
    QTest::newRow("sung")         << QString(QChar(0x266A)) + " la la la " + QChar(0x266A) << "";
    QTest::newRow("question marks") << "??"               << "";
    QTest::newRow("ellipsis")     << "..."                << "";

    // Captions around real words: the words stay.
    QTest::newRow("leading")  << "(coughs) So the plan is ready." << "So the plan is ready.";
    QTest::newRow("trailing") << "Send it today. (laughs)"        << "Send it today.";
    QTest::newRow("both")     << "*sigh* Fine. [MUSIC]"           << "Fine.";

    // Real speech is untouched, including the phrases whisper often invents.
    QTest::newRow("thanks")   << "Thank you."      << "Thank you.";
    QTest::newRow("you too")  << "You too."        << "You too.";
    QTest::newRow("okay")     << "Okay."           << "Okay.";
    QTest::newRow("mid paren") << "The total (including tax) is $40." << "The total (including tax) is $40.";
    QTest::newRow("number")   << "42"              << "42";
    QTest::newRow("trims")    << "  Hello there.  " << "Hello there.";
}

void NonSpeechFilterTest::clean()
{
    QFETCH(QString, in);
    QFETCH(QString, out);
    QCOMPARE(NonSpeechFilter::clean(in), out);
}

QTEST_APPLESS_MAIN(NonSpeechFilterTest)
#include "tst_nonspeechfilter.moc"
