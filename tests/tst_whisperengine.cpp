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
// and assert on the recognized text and the engine's session behaviour.  The
// engine's threading itself (loads, backlog, stopping) is ThreadedSttEngine's,
// tested without a model in tst_threadedsttengine; this checks it with whisper.
//
// Needs a real whisper model and a speech WAV.  Both are taken from the
// environment so CI can supply them without committing large binaries:
//   TRACKTYPE_TEST_MODEL — path to a ggml model (e.g. ggml-tiny.en.bin)
//   TRACKTYPE_TEST_WAV   — path to a 16 kHz mono 16-bit PCM WAV (falls back to
//                          <fixtures>/jfk.wav if that file is present)
// When neither is available (typical local dev) those tests are skipped; the
// ones that need no model still run.
class WhisperEngineTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void supersededLoadIsNotReported();
    void recognizesSpeechFromWav();
    void stopFlushesOpenUtterance();
    void burstOfSmallBuffersIsNotDropped();

private:
    // Load the model into `engine`; false (with a test failure) on error.
    bool loadModel(WhisperSttEngine& engine);

    QString    m_model;
    QByteArray m_pcm;        // the fixture's speech, mono / 16 kHz / s16
    QString    m_skipReason; // why the model tests skip; empty when they run
};

// At the top of each test that needs the model and the WAV.
#define REQUIRE_MODEL() \
    do { if (!m_skipReason.isEmpty()) QSKIP(qPrintable(m_skipReason)); } while (0)

void WhisperEngineTest::initTestCase()
{
    m_model = qEnvironmentVariable("TRACKTYPE_TEST_MODEL");
    if (m_model.isEmpty() || !QFile::exists(m_model)) {
        m_skipReason = QStringLiteral("TRACKTYPE_TEST_MODEL not set/found — skipping whisper integration test.");
        return;
    }

    QString wav = qEnvironmentVariable("TRACKTYPE_TEST_WAV");
    if (wav.isEmpty())
        wav = QStringLiteral(TT_FIXTURE_DIR "/jfk.wav");
    if (wav.isEmpty() || !QFile::exists(wav)) {
        m_skipReason = QStringLiteral("No speech WAV available — skipping whisper integration test.");
        return;
    }

    const TestWav fixture = TestWav::read(wav);
    QVERIFY2(fixture.ok(), qPrintable(QStringLiteral("could not read WAV fixture: %1")
                                          .arg(fixture.error)));
    QVERIFY2(fixture.isSttFormat(),
             qPrintable(QStringLiteral("WAV fixture is %1, needs 16000 Hz mono 16-bit PCM")
                            .arg(fixture.describeFormat())));
    m_pcm = fixture.pcm;
    QVERIFY2(!m_pcm.isEmpty(), "WAV fixture has no audio");
}

// Two loads in a row: only the second is answered, even though the worker
// finishes the first one too.  Missing files fail fast, so no model is needed:
// this also checks that WhisperDecoder::load() refuses them cleanly.
void WhisperEngineTest::supersededLoadIsNotReported()
{
    WhisperSttEngine engine;
    QSignalSpy failed(&engine, &SttEngine::modelLoadFailed);
    QSignalSpy loaded(&engine, &SttEngine::modelLoaded);
    engine.loadModel(QStringLiteral("/nonexistent/first.bin"));
    engine.loadModel(QStringLiteral("/nonexistent/second.bin"));

    QVERIFY(failed.wait(10000));
    QTest::qWait(200);   // give a stale answer time to arrive, if it were sent
    QCOMPARE(failed.count(), 1);
    QVERIFY(failed.at(0).at(0).toString().contains(QStringLiteral("second.bin")));
    QCOMPARE(loaded.count(), 0);
    QVERIFY(!engine.isModelLoaded());
}

bool WhisperEngineTest::loadModel(WhisperSttEngine& engine)
{
    engine.setLanguage("en");
    QSignalSpy loaded(&engine, &SttEngine::modelLoaded);
    QSignalSpy errors(&engine, &SttEngine::modelLoadFailed);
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
    REQUIRE_MODEL();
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
    REQUIRE_MODEL();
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
    REQUIRE_MODEL();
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
