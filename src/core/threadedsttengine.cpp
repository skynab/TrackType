#include "threadedsttengine.h"

#include "logging.h"
#include "pcmformat.h"
#include "recognitionsession.h"
#include "speechdecoder.h"

#include <QThread>
#include <QString>
#include <climits>
#include <utility>

namespace {
// Milliseconds of pipeline-format audio in `bytes`, capped to fit an int.
int msIn(qint64 bytes)
{
    return int(qMin<qint64>(PcmFormat::msForBytes(bytes), INT_MAX));
}
} // namespace

// ─────────────────────────────────────────────────────────────────────────────
//  SttWorker — lives on the worker QThread: owns the loaded SpeechDecoder and
//  the RecognitionSession that decodes with it, so every blocking decoder call
//  runs here.  The session decides what to decode and when; the worker loads
//  models, hands audio on and reports the text back as signals.
//
//  Keeping up: a decode blocks the worker for a while (whisper always encodes
//  a full 30 s window), and audio queues up meanwhile.  lagMs() tells the
//  session how far behind that leaves it, so it can skip partials.
// ─────────────────────────────────────────────────────────────────────────────
class SttWorker : public QObject
{
    Q_OBJECT
public:
    // `running` and `queuedBytes` belong to the engine, which outlives the worker.
    SttWorker(ThreadedSttEngine::DecoderLoader loader,
              const std::atomic<bool>* running, std::atomic<qint64>* queuedBytes)
        : m_loader(std::move(loader))
        , m_running(running)
        , m_queuedBytes(queuedBytes)
        , m_session({
              [this]{ return lagMs(); },
              [this](const QString& text){ emit partialTranscript(text); },
              [this](const QString& text){ emit finalTranscript(text); },
              [this]{ emit errorOccurred(tr("Speech recognition failed.")); },
          })
    {
    }

public slots:
    // `generation` identifies the request; it comes back with the outcome so
    // the engine can ignore a load that a newer one superseded.
    void loadModel(const QString& modelPath, int generation)
    {
        m_session.setDecoder(nullptr);   // before the old model goes
        m_decoder.reset();               // ...and before the new one loads
        m_decoder = m_loader(modelPath);
        m_session.setDecoder(m_decoder.get());

        if (m_decoder) {
            qCInfo(lcStt, "loaded %s (%s)", qUtf8Printable(modelPath),
                   m_decoder->isMultilingual() ? "multilingual" : "English only");
            emit modelLoaded(generation);
        } else {
            emit modelLoadFailed(generation,
                                 tr("Failed to load speech model: %1").arg(modelPath));
        }
    }

    void setLanguage(const QString& lang)                   { m_session.setLanguage(lang); }
    void setVocabulary(const QStringList& terms)            { m_session.setVocabulary(terms); }
    void setDecodeOptions(const DecodeOptions& options)     { m_session.setOptions(options); }

    // A buffer of contiguous pipeline-format PCM.
    void process(const QByteArray& pcm)
    {
        m_currentBytes = int(pcm.size());
        m_session.push(pcm);   // ignored while no model is loaded
        // Always: keeps the engine's in-flight byte count honest.  Here rather
        // than through a signal, which would wait for the owner's thread: while
        // that is busy, the backlog would seem to grow and audio be dropped.
        m_queuedBytes->fetch_sub(pcm.size());
    }

    // End of a dictation session: finalize whatever utterance is still open
    // (the user often stops within a moment of the last word, before the
    // silence gap would have finalized it), then start clean.
    void flush()
    {
        m_session.endSession();
        emit flushed();
    }

signals:
    void modelLoaded(int generation);
    void modelLoadFailed(int generation, const QString& message);
    void errorOccurred(const QString& message);
    void partialTranscript(const QString& text);
    void finalTranscript(const QString& text);
    void flushed();

private:
    // Audio queued beyond the buffer being processed, in ms; -1 once the
    // session is ending (only the final matters then).
    int lagMs() const
    {
        if (!m_running->load())
            return -1;
        const qint64 behind = m_queuedBytes->load() - m_currentBytes;
        return behind <= 0 ? 0 : msIn(behind);
    }

    const ThreadedSttEngine::DecoderLoader m_loader;
    const std::atomic<bool>*   m_running;       // engine's session flag
    std::atomic<qint64>*       m_queuedBytes;   // engine's in-flight audio

    std::unique_ptr<SpeechDecoder> m_decoder;   // the loaded model, if any
    int                m_currentBytes = 0;      // size of the buffer being processed
    RecognitionSession m_session;               // after m_decoder: destroyed first
};

// ─────────────────────────────────────────────────────────────────────────────
//  ThreadedSttEngine
// ─────────────────────────────────────────────────────────────────────────────
namespace {
// Run `call` on the worker's thread.  Calls queued this way run in the order
// they were queued, so a flush always runs after the audio fed before it.
template <typename Call>
void onWorker(SttWorker* worker, Call&& call)
{
    QMetaObject::invokeMethod(worker, std::forward<Call>(call), Qt::QueuedConnection);
}
} // namespace

ThreadedSttEngine::ThreadedSttEngine(DecoderLoader loader, QObject* parent)
    : SttEngine(parent)
    , m_thread(new QThread(this))
{
    // Created here, not in the initializer list, so the atomics it points at are
    // already initialized.
    m_worker = new SttWorker(std::move(loader), &m_running, &m_queuedBytes);
    m_worker->moveToThread(m_thread);
    // Worker is destroyed by the thread on shutdown (canonical QThread pattern).
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    // Engine → worker calls go through onWorker(), above.
    // Worker → engine: update state and re-emit on the owning thread.
    // A load's outcome counts only if no newer loadModel() came after it: the
    // worker answers every request in turn, so an older model can report in
    // after a newer one was asked for.
    connect(m_worker, &SttWorker::modelLoaded, this, [this](int generation){
        if (generation != m_loadGeneration)
            return;
        m_modelLoaded.store(true);
        emit modelLoaded();
    });
    connect(m_worker, &SttWorker::modelLoadFailed,
            this, [this](int generation, const QString& message){
        if (generation != m_loadGeneration)
            return;
        emit modelLoadFailed(message);
    });
    connect(m_worker, &SttWorker::errorOccurred,
            this, &ThreadedSttEngine::errorOccurred);
    connect(m_worker, &SttWorker::partialTranscript,
            this, &ThreadedSttEngine::partialTranscript);
    connect(m_worker, &SttWorker::finalTranscript,
            this, &ThreadedSttEngine::finalTranscript);
    // The session's trailing finalTranscript (if any) was queued before this,
    // so stopped() follows it, as the SttEngine contract promises.
    connect(m_worker, &SttWorker::flushed,
            this, &ThreadedSttEngine::stopped);

    m_thread->start();
}

ThreadedSttEngine::~ThreadedSttEngine()
{
    // Thread teardown also runs the worker's deferred deletion, which frees the
    // decoder on the worker thread.
    m_thread->quit();
    m_thread->wait();
}

void ThreadedSttEngine::loadModel(const QString& modelPath)
{
    m_modelLoaded.store(false);
    const int generation = ++m_loadGeneration;
    onWorker(m_worker, [w = m_worker, modelPath, generation] {
        w->loadModel(modelPath, generation);
    });
}

void ThreadedSttEngine::setLanguage(const QString& lang)
{
    onWorker(m_worker, [w = m_worker, lang] { w->setLanguage(lang); });
}

void ThreadedSttEngine::setVocabulary(const QStringList& terms)
{
    onWorker(m_worker, [w = m_worker, terms] { w->setVocabulary(terms); });
}

void ThreadedSttEngine::setDecodeOptions(const DecodeOptions& options)
{
    m_decode = options;
    onWorker(m_worker, [w = m_worker, options] { w->setDecodeOptions(options); });
}

int ThreadedSttEngine::queuedMs() const
{
    return msIn(m_queuedBytes.load());
}

int ThreadedSttEngine::droppedMs() const
{
    return msIn(m_droppedBytes.load());
}

void ThreadedSttEngine::start()
{
    if (!m_modelLoaded.load()) {
        emit errorOccurred(tr("Cannot start: speech model is not loaded yet."));
        return;
    }
    if (m_running.exchange(true))
        return;   // already running
    m_warnedDropThisSession.store(false);
}

void ThreadedSttEngine::stop()
{
    if (!m_running.exchange(false))
        return;
    // Audio already queued is still processed; the flush then finalizes any
    // open utterance and the worker answers with flushed() → stopped().
    onWorker(m_worker, [w = m_worker] { w->flush(); });
}

// Called on the thread that reads the microphone: only atomics and the queue.
void ThreadedSttEngine::feedAudio(const QByteArray& pcm)
{
    if (!m_running.load() || !m_modelLoaded.load())
        return;
    // The backlog is bounded by audio duration, not buffer count, so it holds
    // the same amount of speech whatever buffer size the audio backend uses.
    // It only fills if the model is persistently slower than real time.  An
    // empty queue always takes the buffer, however long it is.
    const qint64 maxBytes = PcmFormat::bytesForMs(kMaxBacklogMs);
    const qint64 queued = m_queuedBytes.load();
    if (queued > 0 && queued + pcm.size() > maxBytes) {
        m_droppedBytes.fetch_add(pcm.size());
        if (!m_warnedDropThisSession.exchange(true)) {
            qCWarning(lcStt, "recognizer is more than %d s behind; dropping "
                      "audio. Try a smaller/faster speech model.", kMaxBacklogMs / 1000);
        }
        return;
    }
    m_queuedBytes.fetch_add(pcm.size());
    onWorker(m_worker, [w = m_worker, pcm] { w->process(pcm); });
}

#include "threadedsttengine.moc"
