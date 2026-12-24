#include <QtTest>
#include <QTemporaryDir>

#include "evalprompts.h"
#include "testwav.h"

// What the clip recorder (recordclips.cpp) reads and writes: the prompts that
// come with the eval, and WAV files the eval reads back unchanged.
class EvalClipsTest : public QObject
{
    Q_OBJECT

private slots:
    void promptsAreRead();
    void badLinesAreReported();
    void shippedPromptsAreGood();
    void wavRoundTrips();
};

void EvalClipsTest::promptsAreRead()
{
    QStringList problems;
    const auto prompts = EvalPrompt::parse(
        QStringLiteral("# comment\n\n a | Say this. \r\nb | | cough\n"), &problems);
    QVERIFY(problems.isEmpty());
    QCOMPARE(prompts.size(), 2);
    QCOMPARE(prompts.at(0).name, QStringLiteral("a"));
    QCOMPARE(prompts.at(0).say, QStringLiteral("Say this."));
    QCOMPARE(prompts.at(1).say, QString());
    QCOMPARE(prompts.at(1).action, QStringLiteral("cough"));
}

void EvalClipsTest::badLinesAreReported()
{
    QStringList problems;
    const auto prompts = EvalPrompt::parse(
        QStringLiteral("a | x\na | twice\nno text\n../b | x\n | x\nc | x | y\nd | x | | z\n"),
        &problems);
    QCOMPARE(prompts.size(), 1);
    QCOMPARE(problems.size(), 6);
}

void EvalClipsTest::shippedPromptsAreGood()
{
    QFile file(QStringLiteral(TT_EVAL_PROMPTS));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QStringList problems;
    const auto prompts = EvalPrompt::parse(QString::fromUtf8(file.readAll()), &problems);
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
    QVERIFY(prompts.size() >= 20);
}

void EvalClipsTest::wavRoundTrips()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("a.wav"));
    QByteArray pcm;
    for (int i = 0; i < 32000; ++i)
        pcm += char(i * 7);
    QVERIFY(TestWav::write(path, pcm));
    const TestWav wav = TestWav::read(path);
    QVERIFY2(wav.ok(), qPrintable(wav.error));
    QVERIFY(wav.isSttFormat());
    QCOMPARE(wav.pcm, pcm);
    QCOMPARE(wav.durationMs(), 1000);
    QVERIFY(!TestWav::write(path, pcm));   // never over a recording
}

QTEST_GUILESS_MAIN(EvalClipsTest)
#include "tst_evalclips.moc"
