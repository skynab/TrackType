#include <QtTest>
#include "transcriptprocessor.h"

// Deterministic tests for the command map + dictation passthrough.  No window,
// no recognizer — pure text transform, so it runs headless on every platform.
class TranscriptProcessorTest : public QObject
{
    Q_OBJECT

private slots:
    void builtinCommands();
    void commandIsCaseAndPunctuationInsensitive();
    void bracketsPlaceCursor();
    void cursorBackCountsUserVisibleCharacters();
    void dictationPassesThrough();
    void customCommandsOverride();
    void commandsFitTheTextAroundThem_data();
    void commandsFitTheTextAroundThem();
    void commandsUnspacedWithoutAutoFormat();
    void recognizersPeriodIsNotDoubled();
    void inlineCommands_data();
    void inlineCommands();
    void inlineCaretCommand();
    void inlineCommandsAreOptIn();
};

void TranscriptProcessorTest::builtinCommands()
{
    TranscriptProcessor p;
    QCOMPARE(p.processFinal("new line").text, QStringLiteral("\n"));
    QCOMPARE(p.processFinal("period").text,   QStringLiteral("."));
}

void TranscriptProcessorTest::commandIsCaseAndPunctuationInsensitive()
{
    TranscriptProcessor p;
    // The recognizer often returns capitalized text with trailing punctuation.
    QCOMPARE(p.processFinal("New line.").text, QStringLiteral("\n"));
    QCOMPARE(p.processFinal("  PERIOD ").text, QStringLiteral("."));
}

void TranscriptProcessorTest::bracketsPlaceCursor()
{
    TranscriptProcessor p;
    const TranscriptProcessor::Result r = p.processFinal("brackets");
    QCOMPARE(r.text, QStringLiteral("[]"));
    QCOMPARE(r.cursorBack, 1);   // caret moves left once → between the brackets
}

void TranscriptProcessorTest::cursorBackCountsUserVisibleCharacters()
{
    // An emoji after the caret marker is one Left-arrow press, not two.
    TranscriptProcessor p;
    QMap<QString, QString> cmds;
    cmds.insert("wrap", QStringLiteral("(") + TranscriptProcessor::CursorMark
                        + QStringLiteral(")") + QString::fromUtf8("\xF0\x9F\x98\x80"));
    p.setCommands(cmds);
    QCOMPARE(p.processFinal("wrap").cursorBack, 2);
}

void TranscriptProcessorTest::dictationPassesThrough()
{
    TranscriptProcessor p;   // auto-format on by default
    // Not a command → normalized dictation.
    QCOMPARE(p.processFinal("hello world").text, QStringLiteral("Hello world"));
    QCOMPARE(p.processFinal("again").text,       QStringLiteral(" again"));
}

void TranscriptProcessorTest::customCommandsOverride()
{
    TranscriptProcessor p;
    QMap<QString, QString> cmds;
    cmds.insert("smiley", ":)");
    p.setCommands(cmds);
    QCOMPARE(p.processFinal("smiley").text, QStringLiteral(":)"));
    // "period" is no longer a command now → treated as dictation.
    QCOMPARE(p.processFinal("period").text, QStringLiteral(" Period"));
}

// Everything typed for a run of utterances, some of them commands.  (Text
// dictated after a caret command is shown after it here, not inside it.)
void TranscriptProcessorTest::commandsFitTheTextAroundThem_data()
{
    QTest::addColumn<QStringList>("said");
    QTest::addColumn<QString>("typed");

    QTest::newRow("period")       << QStringList{"hello", "period", "next"}      << "Hello. Next";
    QTest::newRow("comma")        << QStringList{"hello", "comma", "next"}       << "Hello, next";
    QTest::newRow("new line")     << QStringList{"hello", "new line", "next"}    << "Hello\nNext";
    QTest::newRow("after a line") << QStringList{"hello", "new line", "sign off"} << "Hello\nRegards";
    QTest::newRow("brackets")     << QStringList{"see", "brackets", "note"}      << "See []note";
    QTest::newRow("brackets first") << QStringList{"brackets", "note"}           << "[]Note";
    QTest::newRow("open paren")   << QStringList{"see", "open paren", "note"}    << "See (note";
    QTest::newRow("hyphen")       << QStringList{"well", "hyphen", "known"}      << "Well-known";
    QTest::newRow("smiley")       << QStringList{"done.", "smiley", "next"}      << "Done. :) Next";
    QTest::newRow("words")        << QStringList{"call", "my office", "today"}   << "Call Room 12 today";
    QTest::newRow("empty")        << QStringList{"hello", "nothing", "next"}     << "Hello next";
    QTest::newRow("Chinese")      << QStringList{"你好", "full stop", "世界"}     << "你好。世界";
}

void TranscriptProcessorTest::commandsFitTheTextAroundThem()
{
    QFETCH(QStringList, said);
    QFETCH(QString, typed);

    QMap<QString, QString> cmds = TranscriptProcessor::defaultCommands();
    cmds.insert("comma",      ",");
    cmds.insert("sign off",   "Regards");
    cmds.insert("open paren", "(");
    cmds.insert("hyphen",     "-");
    cmds.insert("smiley",     ":)");
    cmds.insert("my office",  "Room 12");
    cmds.insert("nothing",    "");
    cmds.insert("full stop",  "。");
    TranscriptProcessor p;
    p.setCommands(cmds);

    QString all;
    for (const QString& s : said)
        all += p.processFinal(s).text;
    QCOMPARE(all, typed);
}

void TranscriptProcessorTest::commandsUnspacedWithoutAutoFormat()
{
    TranscriptProcessor p;
    p.setAutoFormat(false);
    QCOMPARE(p.processFinal("see").text,      QStringLiteral("see"));
    QCOMPARE(p.processFinal("brackets").text, QStringLiteral("[]"));
}

void TranscriptProcessorTest::recognizersPeriodIsNotDoubled()
{
    TranscriptProcessor p;
    QCOMPARE(p.processFinal("Hello.").text, QStringLiteral("Hello."));
    QCOMPARE(p.processFinal("Period.").text, QString());             // already there
    QCOMPARE(p.processFinal("period").text, QStringLiteral("."));    // said again: meant
    QCOMPARE(p.processFinal("Next?").text, QStringLiteral(" Next?"));
    QCOMPARE(p.processFinal("period").text, QStringLiteral("."));    // another mark
    p.processFinal("Done.");
    p.reset();   // another session, maybe another document
    QCOMPARE(p.processFinal("period").text, QStringLiteral("."));
}

void TranscriptProcessorTest::inlineCommands_data()
{
    QTest::addColumn<QString>("said");
    QTest::addColumn<QString>("typed");

    QTest::newRow("comma")          << "hello comma world"                   << "Hello, world";
    QTest::newRow("its own marks")  << "Hello, comma, world."                << "Hello, world.";
    QTest::newRow("period")         << "It works. Period. Next one"          << "It works. Next one";
    QTest::newRow("question mark")  << "are you there question mark"         << "Are you there?";
    QTest::newRow("new line")       << "First item, new line, second item."  << "First item\nSecond item.";
    QTest::newRow("after a period") << "Done. New paragraph. Then more."     << "Done.\n\nThen more.";
    QTest::newRow("two in a row")   << "Bye exclamation mark new line Ann"   << "Bye!\nAnn";
    QTest::newRow("first")          << "new line hello"                      << "\nHello";
    QTest::newRow("longest wins")   << "see new line item now"               << "See * now";
    QTest::newRow("part of a word") << "the commander has periods"           << "The commander has periods";
    QTest::newRow("mark inside")    << "something new. Line up"              << "Something new. Line up";
    QTest::newRow("none")           << "just some words."                    << "Just some words.";
}

void TranscriptProcessorTest::inlineCommands()
{
    QFETCH(QString, said);
    QFETCH(QString, typed);
    QMap<QString, QString> cmds = TranscriptProcessor::defaultCommands();
    cmds.insert("new line item", "*");
    TranscriptProcessor p;
    p.setCommands(cmds);
    p.setInlineCommands(true);
    const TranscriptProcessor::Result r = p.processFinal(said);
    QCOMPARE(r.text, typed);
    QCOMPARE(r.cursorBack, 0);
}

// What follows a caret command goes where it leaves the caret.
void TranscriptProcessorTest::inlineCaretCommand()
{
    TranscriptProcessor p;
    p.setInlineCommands(true);
    TranscriptProcessor::Result r = p.processFinal("see brackets note one");
    QCOMPARE(r.text, QStringLiteral("See [note one]"));
    QCOMPARE(r.cursorBack, 1);
    p.reset();
    r = p.processFinal("a brackets b parentheses c");
    QCOMPARE(r.text, QStringLiteral("A [b (c)]"));
    QCOMPARE(r.cursorBack, 2);
}

void TranscriptProcessorTest::inlineCommandsAreOptIn()
{
    const QString said = QStringLiteral("A long period of time");
    TranscriptProcessor p;
    QCOMPARE(p.processFinal(said).text, said);
    p.reset();
    p.setInlineCommands(true);
    p.setAutoFormat(false);   // nothing would fit them into the sentence
    QCOMPARE(p.processFinal(said).text, said);
}

QTEST_APPLESS_MAIN(TranscriptProcessorTest)
#include "tst_transcriptprocessor.moc"
