#include <QtTest>
#include <QSignalSpy>
#include <QFile>
#include "whisperengine.h"
#include "transcriptprocessor.h"
#include "testwav.h"

#ifndef TT_FIXTURE_DIR
#  define TT_FIXTURE_DIR ""
#endif

// Integration tests: feed a short speech WAV through WhisperSttEngine end to end
// and assert on the recognized text and the engine's session behaviour.
//
// Needs a real whisper model and a speech WAV.  Both are taken from the
// environment so CI can supply them without committing large binaries:
//   TRACKTYPE_TEST_MODEL — path to a ggml model (e.g. ggml-tiny.en.bin)
//   TRACKTYPE_TEST_WAV   — path to a 16 kHz mono 16-bit PCM WAV (falls back to
//                          <fixtures>/jfk.wav if that file is present)
// When neither is available (typical local dev) the tests are skipped.
class WhisperEngineTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void recognizesSpeechFromWav();
    void stopFlushesOpenUtterance();
    void burstOfSmallBuffersIsNotDropped();

private:
    // Load the model into `engine`; false (with a test failure) on error.
    bool loadModel(WhisperSttEngine& engine);

    QString    m_model;
    QByteArray m_pcm;   // the fixture's speech, mono / 16 kHz / s16
};

void WhisperEngineTest::initTestCase()
{
    m_model = qEnvironmentVariable("TRACKTYPE_TEST_MODEL");
    if (m_model.isEmpty() || !QFile::exists(m_model))
        QSKIP("TRACKTYPE_TEST_MODEL not set/found — skipping whisper integration test.");

    QString wav = qEnvironmentVariable("TRACKTYPE_TEST_WAV");
    if (wav.isEmpty())
        wav = QStringLiteral(TT_FIXTURE_DIR "/jfk.wav");
    if (wav.isEmpty() || !QFile::exists(wav))
        QSKIP("No speech WAV available — skipping whisper integration test.");

    const TestWav fixture = TestWav::read(wav);
    QVERIFY2(fixture.ok(), qPrintable(QStringLiteral("could not read WAV fixture: %1")
                                          .arg(fixture.error)));
    QVERIFY2(fixture.isSttFormat(),
             qPrintable(QStringLiteral("WAV fixture is %1, needs 16000 Hz mono 16-bit PCM")
                            .arg(fixture.describeFormat())));
    m_pcm = fixture.pcm;
    QVERIFY2(!m_pcm.isEmpty(), "WAV fixture has no audio");
}

bool WhisperEngineTest::loadModel(WhisperSttEngine& engine)
{
    engine.setLanguage("en");
    QSignalSpy loaded(&engine, &SttEngine::modelLoaded);
    QSignalSpy errors(&engine, &SttEngine::errorOccurred);
    engine.loadModel(m_model);
    [&]{
        QVERIFY2(loaded.wait(60000) || !errors.isEmpty(), "model did not load");
        QVERIFY2(errors.isEmpty(), "engine reported an error while loading the model");
        QVERIFY(engine.isModelLoaded());
    }();
    return engine.isModelLoaded() && errors.isEmpty();
}

void WhisperEngineTest::recognizesSpeechFromWav()
{
    WhisperSttEngine engine;
    if (!loadModel(engine))
        return;

    engine.start();
    QVERIFY(engine.isRunning());

    QSignalSpy finals(&engine, &SttEngine::finalTranscript);
    QSignalSpy stopped(&engine, &SttEngine::stopped);

    // Feed the speech, then silence so the VAD finalizes the last utterance,
    // then stop; every final (the clip's pauses may split it) precedes stopped().
    engine.feedAudio(m_pcm);
    QTest::qWait(50);
    engine.feedAudio(QByteArray(PcmFormat::bytesForMs(2000), '\0'));   // 2 s of silence
    engine.stop();

    QVERIFY2(stopped.wait(120000), "engine did not report stopped() in time");
    QVERIFY2(!finals.isEmpty(), "no finalTranscript was emitted");

    // End-to-end: pipe each final transcript through the same TranscriptProcessor
    // the app uses, and assert the post-processing text is correct.
    TranscriptProcessor processor;
    QString text;
    for (const QList<QVariant>& sig : finals)
        text += processor.processFinal(sig.at(0).toString()).text + ' ';

    QVERIFY2(text.contains("country", Qt::CaseInsensitive),
             qPrintable(QStringLiteral("unexpected transcript: '%1'").arg(text)));
}

// Stopping right after the last word (no trailing silence for the VAD) must still
// produce that utterance's text, before stopped(), instead of holding it over
// into the next session.
void WhisperEngineTest::stopFlushesOpenUtterance()
{
    WhisperSttEngine engine;
    if (!loadModel(engine))
        return;

    QStringList events;
    QString finalText;
    connect(&engine, &SttEngine::finalTranscript, &engine, [&](const QString& t){
        events << QStringLiteral("final");
        finalText += t + ' ';
    });
    connect(&engine, &SttEngine::stopped, &engine, [&]{ events << QStringLiteral("stopped"); });

    engine.start();
    engine.feedAudio(m_pcm);   // speech only: nothing has finalized it yet
    engine.stop();
    QVERIFY(!engine.isRunning());

    QTRY_VERIFY_WITH_TIMEOUT(events.contains(QStringLiteral("stopped")), 120000);
    // One or more finals (the clip's own pauses may split it), then stopped().
    QVERIFY2(events.size() >= 2, qPrintable(events.join(QLatin1Char(' '))));
    QCOMPARE(events.last(), QStringLiteral("stopped"));
    QCOMPARE(events.count(QStringLiteral("stopped")), 1);
    QVERIFY2(finalText.contains("country", Qt::CaseInsensitive),
             qPrintable(QStringLiteral("unexpected transcript: '%1'").arg(finalText)));

    // The next session starts clean: silence alone produces no text.
    events.clear();
    engine.start();
    engine.feedAudio(QByteArray(PcmFormat::bytesForMs(1000), '\0'));
    engine.stop();
    QTRY_VERIFY_WITH_TIMEOUT(events.contains(QStringLiteral("stopped")), 120000);
    QCOMPARE(events, (QStringList{ QStringLiteral("stopped") }));
}

// Audio arriving while the worker is busy must queue, not be dropped, however
// small the backend's buffers are: the backlog limit is a duration.
void WhisperEngineTest::burstOfSmallBuffersIsNotDropped()
{
    WhisperSttEngine engine;
    if (!loadModel(engine))
        return;

    QString finalText;
    QSignalSpy stopped(&engine, &SttEngine::stopped);
    connect(&engine, &SttEngine::finalTranscript, &engine,
            [&](const QString& t){ finalText += t + ' '; });

    // 5 s of speech as 500 × 10 ms buffers, handed over without letting the
    // worker report progress in between (as during a long decode).
    const int bytesPer10Ms = int(PcmFormat::bytesForMs(10));
    const QByteArray speech = m_pcm.left(qMin<qsizetype>(m_pcm.size(), 500 * bytesPer10Ms));
    engine.start();
    for (int off = 0; off < speech.size(); off += bytesPer10Ms)
        engine.feedAudio(speech.mid(off, bytesPer10Ms));

    QCOMPARE(engine.droppedMs(), 0);
    QVERIFY2(engine.queuedMs() > 0, "nothing was queued");

    engine.stop();
    QVERIFY2(stopped.wait(120000), "engine did not report stopped()");
    QCOMPARE(engine.queuedMs(), 0);
    QCOMPARE(engine.droppedMs(), 0);
    QVERIFY2(finalText.contains("Americans", Qt::CaseInsensitive),
             qPrintable(QStringLiteral("unexpected transcript: '%1'").arg(finalText)));
}

QTEST_MAIN(WhisperEngineTest)
#include "tst_whisperengine.moc"
