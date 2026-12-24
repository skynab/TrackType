#include <QtTest>
#include <QMutex>
#include <QMutexLocker>
#include <QSignalSpy>
#include <QThread>
#include <memory>

#include "pcmformat.h"
#include "speechdecoder.h"
#include "synthaudio.h"
#include "threadedsttengine.h"
#include "utterancesegmenter.h"

// ThreadedSttEngine over fake decoders: model loads (only the latest one
// answered, the decoder made and freed on the worker thread), sessions (the
// open utterance finalized before stopped()), the backlog bound and what
// reaches the decoder.  No whisper and no model, so it runs everywhere;
// tst_whisperengine covers the same engine over whisper.cpp.

using SynthAudio::speech;
using SynthAudio::silence;

namespace {

constexpr int kWaitMs = 10000;

// What the fake decoders saw, shared with the test across threads.
struct DecoderLog
{
    QMutex mutex;
    QList<SpeechDecoder::Request> finals;   // final decodes asked for, in order
    bool   fail = false;                    // every decode fails
    int    live = 0;                        // decoders not yet destroyed
    QList<QThread*> loadedOn;               // the thread each loader call ran on
    QList<int>      liveAtLoad;             // decoders alive when each load began
    QList<QThread*> destroyedOn;            // the thread each decoder died on

    QList<SpeechDecoder::Request> finalRequests()
    {
        QMutexLocker lock(&mutex);
        return finals;
    }
};

// Answers previews with "partial" and finals with "final 1", "final 2", ...
class FakeDecoder : public SpeechDecoder
{
public:
    FakeDecoder(std::shared_ptr<DecoderLog> log, bool multilingual)
        : m_log(std::move(log)), m_multilingual(multilingual)
    {
        QMutexLocker lock(&m_log->mutex);
        ++m_log->live;
    }
    ~FakeDecoder() override
    {
        QMutexLocker lock(&m_log->mutex);
        --m_log->live;
        m_log->destroyedOn << QThread::currentThread();
    }

    bool isMultilingual() const override { return m_multilingual; }
    Detection detectLanguage(const std::vector<float>&) override
    {
        return {QStringLiteral("de"), 0.9f};
    }
    std::optional<QString> transcribe(const std::vector<float>& samples,
                                      const Request& request) override
    {
        QMutexLocker lock(&m_log->mutex);
        if (m_log->fail || samples.empty())
            return std::nullopt;
        if (request.preview)
            return QStringLiteral("partial");
        m_log->finals << request;
        return QStringLiteral("final %1").arg(++m_finals);
    }

private:
    std::shared_ptr<DecoderLog> m_log;
    bool m_multilingual;
    int  m_finals = 0;
};

// Model "files": a path containing "missing" does not load; one containing
// "multi" is a multilingual model; anything else is English only.
ThreadedSttEngine::DecoderLoader fakeLoader(const std::shared_ptr<DecoderLog>& log)
{
    return [log](const QString& path) -> std::unique_ptr<SpeechDecoder> {
        {
            QMutexLocker lock(&log->mutex);
            log->loadedOn << QThread::currentThread();
            log->liveAtLoad << log->live;
        }
        if (path.contains(QLatin1String("missing")))
            return nullptr;
        return std::make_unique<FakeDecoder>(log, path.contains(QLatin1String("multi")));
    };
}

// One utterance: `ms` of speech, then enough silence to finalize it.
QByteArray utterance(int ms = 2000)
{
    return speech(ms) + silence(UtteranceSegmenter::kFinalizeSilenceMs + 200);
}

} // namespace

class ThreadedSttEngineTest : public QObject
{
    Q_OBJECT

private slots:
    void loadRunsOnTheWorkerThread();
    void loadFailureIsReported();
    void onlyTheLatestLoadIsAnswered_data();
    void onlyTheLatestLoadIsAnswered();
    void startNeedsALoadedModel();
    void stopFinalizesTheOpenUtteranceBeforeStopped();
    void nextSessionStartsClean();
    void audioOutsideASessionIsIgnored();
    void backlogIsBoundedByDuration();
    void emptyQueueTakesALongBuffer();
    void audioFromAnotherThreadIsDecodedWhileTheOwnerIsBusy();
    void languageAndOptionsReachTheDecoder();
    void decodeFailureIsReportedOncePerSession();
    void decoderIsFreedOnReloadAndWithTheEngine();

private:
    // A fresh engine over fake decoders, `path` loaded.
    struct Rig
    {
        std::shared_ptr<DecoderLog> log = std::make_shared<DecoderLog>();
        std::unique_ptr<ThreadedSttEngine> engine =
            std::make_unique<ThreadedSttEngine>(fakeLoader(log));
    };
    static bool load(ThreadedSttEngine& engine, const QString& path);
    // Stop `engine` and wait for stopped(); false if it never came.
    static bool stopAndWait(ThreadedSttEngine& engine);
};

bool ThreadedSttEngineTest::load(ThreadedSttEngine& engine, const QString& path)
{
    QSignalSpy loaded(&engine, &SttEngine::modelLoaded);
    engine.loadModel(path);
    return loaded.wait(kWaitMs) && engine.isModelLoaded();
}

bool ThreadedSttEngineTest::stopAndWait(ThreadedSttEngine& engine)
{
    QSignalSpy stopped(&engine, &SttEngine::stopped);
    engine.stop();
    return stopped.wait(kWaitMs);
}

void ThreadedSttEngineTest::loadRunsOnTheWorkerThread()
{
    Rig r;
    QVERIFY(!r.engine->isModelLoaded());
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));

    QMutexLocker lock(&r.log->mutex);
    QCOMPARE(r.log->loadedOn.size(), 1);
    QVERIFY(r.log->loadedOn.first() != QThread::currentThread());
}

void ThreadedSttEngineTest::loadFailureIsReported()
{
    Rig r;
    QSignalSpy failed(r.engine.get(), &SttEngine::modelLoadFailed);
    QSignalSpy loaded(r.engine.get(), &SttEngine::modelLoaded);
    r.engine->loadModel(QStringLiteral("/models/missing.bin"));

    QVERIFY(failed.wait(kWaitMs));
    QVERIFY(failed.at(0).at(0).toString().contains(QStringLiteral("missing.bin")));
    QCOMPARE(loaded.count(), 0);
    QVERIFY(!r.engine->isModelLoaded());
}

// Two loads asked for before either is answered: the worker finishes both,
// but only the second is reported, whichever way each one goes.
void ThreadedSttEngineTest::onlyTheLatestLoadIsAnswered_data()
{
    QTest::addColumn<QString>("first");
    QTest::addColumn<QString>("second");
    QTest::addColumn<bool>("secondLoads");
    QTest::newRow("loads, then fails") << "en.bin" << "missing.bin" << false;
    QTest::newRow("fails, then loads") << "missing.bin" << "en.bin" << true;
    QTest::newRow("both load")         << "en.bin" << "multi.bin" << true;
}

void ThreadedSttEngineTest::onlyTheLatestLoadIsAnswered()
{
    QFETCH(QString, first);
    QFETCH(QString, second);
    QFETCH(bool, secondLoads);

    Rig r;
    QSignalSpy failed(r.engine.get(), &SttEngine::modelLoadFailed);
    QSignalSpy loaded(r.engine.get(), &SttEngine::modelLoaded);
    r.engine->loadModel(first);
    r.engine->loadModel(second);

    QTRY_COMPARE_WITH_TIMEOUT(loaded.count() + failed.count(), 1, kWaitMs);
    // Both loads ran; a stale answer would have arrived by now.
    QTRY_COMPARE_WITH_TIMEOUT([&]{ QMutexLocker l(&r.log->mutex); return r.log->loadedOn.size(); }(),
                              2, kWaitMs);
    QTest::qWait(50);
    QCOMPARE(loaded.count(), secondLoads ? 1 : 0);
    QCOMPARE(failed.count(), secondLoads ? 0 : 1);
    QCOMPARE(r.engine->isModelLoaded(), secondLoads);
    if (!secondLoads)
        QVERIFY(failed.at(0).at(0).toString().contains(second));
}

void ThreadedSttEngineTest::startNeedsALoadedModel()
{
    Rig r;
    QSignalSpy errors(r.engine.get(), &SttEngine::errorOccurred);
    r.engine->start();
    QCOMPARE(errors.count(), 1);   // before start() returned
    QVERIFY(!r.engine->isRunning());

    r.engine->feedAudio(speech(500));
    QCOMPARE(r.engine->queuedMs(), 0);

    // Once the model is in, it starts, and a second start() changes nothing.
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    r.engine->start();
    r.engine->start();
    QVERIFY(r.engine->isRunning());
    QCOMPARE(errors.count(), 1);
}

// The user stops right after the last word, before the silence that would
// finalize it: its text still comes, and before stopped().
void ThreadedSttEngineTest::stopFinalizesTheOpenUtteranceBeforeStopped()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));

    QStringList events;
    connect(r.engine.get(), &SttEngine::finalTranscript, this,
            [&](const QString& t){ events << t; });
    connect(r.engine.get(), &SttEngine::stopped, this,
            [&]{ events << QStringLiteral("stopped"); });

    r.engine->start();
    r.engine->feedAudio(speech(2000));   // no trailing silence
    r.engine->stop();
    QVERIFY(!r.engine->isRunning());

    QTRY_VERIFY_WITH_TIMEOUT(events.contains(QStringLiteral("stopped")), kWaitMs);
    QCOMPARE(events, (QStringList{ QStringLiteral("final 1"), QStringLiteral("stopped") }));
    QCOMPARE(r.engine->queuedMs(), 0);
}

void ThreadedSttEngineTest::nextSessionStartsClean()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    QSignalSpy finals(r.engine.get(), &SttEngine::finalTranscript);

    r.engine->start();
    r.engine->feedAudio(speech(2000));
    QVERIFY(stopAndWait(*r.engine));
    QCOMPARE(finals.count(), 1);

    // Silence alone: nothing held over from the last session comes out.
    r.engine->start();
    r.engine->feedAudio(silence(1000));
    QVERIFY(stopAndWait(*r.engine));
    QCOMPARE(finals.count(), 1);
}

void ThreadedSttEngineTest::audioOutsideASessionIsIgnored()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    QSignalSpy finals(r.engine.get(), &SttEngine::finalTranscript);

    r.engine->feedAudio(utterance());   // before start()
    QCOMPARE(r.engine->queuedMs(), 0);

    r.engine->start();
    QVERIFY(stopAndWait(*r.engine));
    r.engine->feedAudio(utterance());   // after stop()
    QCOMPARE(r.engine->queuedMs(), 0);

    QTest::qWait(50);
    QCOMPARE(finals.count(), 0);
    QCOMPARE(r.engine->droppedMs(), 0);
}

// While the worker is busy, audio queues up to kMaxBacklogMs of it, counted by
// duration whatever the buffer size; beyond that buffers are dropped and
// counted.  The worker is held in the decode of the first buffer (the decoder
// waits for the log's lock), so nothing leaves the queue meanwhile.
void ThreadedSttEngineTest::backlogIsBoundedByDuration()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    r.engine->start();

    {
        QMutexLocker busy(&r.log->mutex);
        const QByteArray first = utterance();
        r.engine->feedAudio(first);
        const QByteArray tenMs = silence(10);
        const int rest = ThreadedSttEngine::kMaxBacklogMs + 2000
                       - int(PcmFormat::msForBytes(first.size()));
        for (int i = 0; i < rest / 10; ++i)
            r.engine->feedAudio(tenMs);

        QCOMPARE(r.engine->queuedMs(), ThreadedSttEngine::kMaxBacklogMs);
        QCOMPARE(r.engine->droppedMs(), 2000);
    }

    // What was queued is still processed: all of it by stopped().
    QVERIFY(stopAndWait(*r.engine));
    QCOMPARE(r.engine->queuedMs(), 0);
    QCOMPARE(r.engine->droppedMs(), 2000);
}

void ThreadedSttEngineTest::emptyQueueTakesALongBuffer()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    r.engine->start();

    const int longMs = ThreadedSttEngine::kMaxBacklogMs + 5000;
    {
        QMutexLocker busy(&r.log->mutex);   // the worker stays in its decode
        const QByteArray first = utterance();
        r.engine->feedAudio(first + silence(longMs - int(PcmFormat::msForBytes(first.size()))));
        QCOMPARE(r.engine->queuedMs(), longMs);
        QCOMPARE(r.engine->droppedMs(), 0);

        r.engine->feedAudio(silence(10));   // the queue is not empty now
        QCOMPARE(r.engine->droppedMs(), 10);
    }
    QVERIFY(stopAndWait(*r.engine));
}

// The capture thread feeds the engine itself.  With the owner's thread stuck
// (typing a long text), more audio than the backlog holds goes through: it is
// decoded, and none is taken for a backlog and dropped.
void ThreadedSttEngineTest::audioFromAnotherThreadIsDecodedWhileTheOwnerIsBusy()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    QSignalSpy finals(r.engine.get(), &SttEngine::finalTranscript);
    r.engine->start();

    constexpr int kUtterances = 6;   // 3.2 s each: ~19 s of audio in all
    bool keptUp = true;
    std::unique_ptr<QThread> capture(QThread::create([&]{
        const QByteArray one = utterance();
        const qsizetype step = PcmFormat::bytesForMs(20);
        for (int u = 0; u < kUtterances && keptUp; ++u) {
            for (qsizetype off = 0; off < one.size(); off += step)
                r.engine->feedAudio(one.mid(off, step));
            QElapsedTimer waited;
            waited.start();
            while (r.engine->queuedMs() > 0 && (keptUp = waited.elapsed() < kWaitMs))
                QThread::msleep(1);
        }
    }));
    capture->start();
    QVERIFY(capture->wait(kWaitMs * 2));   // no events are handled here meanwhile

    QVERIFY(keptUp);
    QCOMPARE(r.log->finalRequests().size(), kUtterances);
    QCOMPARE(r.engine->droppedMs(), 0);
    QCOMPARE(finals.count(), 0);   // the text waits for this thread
    QVERIFY(stopAndWait(*r.engine));
    QCOMPARE(finals.count(), kUtterances);
}

void ThreadedSttEngineTest::languageAndOptionsReachTheDecoder()
{
    Rig r;
    DecodeOptions options;
    options.beamSize = 3;
    r.engine->setDecodeOptions(options);
    r.engine->setLanguage(QStringLiteral("fr"));
    r.engine->setVocabulary({QStringLiteral("Motive")});
    QCOMPARE(r.engine->decodeOptions().beamSize, 3);
    QVERIFY(load(*r.engine, QStringLiteral("multi.bin")));

    r.engine->start();
    r.engine->feedAudio(utterance());
    QVERIFY(stopAndWait(*r.engine));

    // Set again while running: the next utterance uses it.
    r.engine->setLanguage(QStringLiteral("es"));
    r.engine->start();
    r.engine->feedAudio(utterance());
    QVERIFY(stopAndWait(*r.engine));

    const QList<SpeechDecoder::Request> finals = r.log->finalRequests();
    QCOMPARE(finals.size(), 2);
    QCOMPARE(finals[0].language, QStringLiteral("fr"));
    QCOMPARE(finals[0].beamSize, 3);
    QCOMPARE(finals[0].prompt, QStringLiteral("Motive."));
    QCOMPARE(finals[1].language, QStringLiteral("es"));
}

void ThreadedSttEngineTest::decodeFailureIsReportedOncePerSession()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    {
        QMutexLocker lock(&r.log->mutex);
        r.log->fail = true;
    }
    QSignalSpy errors(r.engine.get(), &SttEngine::errorOccurred);
    QSignalSpy finals(r.engine.get(), &SttEngine::finalTranscript);

    r.engine->start();
    r.engine->feedAudio(utterance() + utterance());
    QVERIFY(stopAndWait(*r.engine));
    QCOMPARE(errors.count(), 1);
    QCOMPARE(finals.count(), 2);   // each utterance still ends, without text
    for (const QList<QVariant>& args : finals)
        QCOMPARE(args.at(0).toString(), QString());

    r.engine->start();
    r.engine->feedAudio(utterance());
    QVERIFY(stopAndWait(*r.engine));
    QCOMPARE(errors.count(), 2);
}

// One model in memory at a time (the old one goes before the next loads),
// freed on the worker thread, and none left once the engine is gone.
void ThreadedSttEngineTest::decoderIsFreedOnReloadAndWithTheEngine()
{
    Rig r;
    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    QVERIFY(load(*r.engine, QStringLiteral("multi.bin")));
    {
        QMutexLocker lock(&r.log->mutex);
        QCOMPARE(r.log->live, 1);
        QCOMPARE(r.log->liveAtLoad, (QList<int>{ 0, 0 }));
        QCOMPARE(r.log->destroyedOn.size(), 1);
        QVERIFY(r.log->destroyedOn.first() != QThread::currentThread());
    }

    // A load that fails leaves no model either.
    QSignalSpy failed(r.engine.get(), &SttEngine::modelLoadFailed);
    r.engine->loadModel(QStringLiteral("missing.bin"));
    QVERIFY(failed.wait(kWaitMs));
    {
        QMutexLocker lock(&r.log->mutex);
        QCOMPARE(r.log->live, 0);
    }

    QVERIFY(load(*r.engine, QStringLiteral("en.bin")));
    r.engine.reset();
    QMutexLocker lock(&r.log->mutex);
    QCOMPARE(r.log->live, 0);
    QVERIFY(r.log->destroyedOn.last() != QThread::currentThread());
}

QTEST_MAIN(ThreadedSttEngineTest)
#include "tst_threadedsttengine.moc"
