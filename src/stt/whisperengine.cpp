#include "whisperengine.h"

#include "languagepolicy.h"
#include "nonspeechfilter.h"
#include "pcmformat.h"
#include "utterancesegmenter.h"
#include "whisper.h"

#include <QElapsedTimer>
#include <QThread>
#include <QString>
#include <climits>
#include <cmath>
#include <utility>
#include <vector>

namespace {
// Milliseconds of pipeline-format audio in `bytes`, capped to fit an int.
int msIn(qint64 bytes)
{
    return int(qMin<qint64>(PcmFormat::msForBytes(bytes), INT_MAX));
}

// CPU threads for one whisper call: all cores, up to 8 (more stops helping).
int decodeThreads()
{
    return qBound(1, QThread::idealThreadCount(), 8);
}
} // namespace

// ─────────────────────────────────────────────────────────────────────────────
//  WhisperWorker — lives on the worker QThread; owns the whisper_context and runs
//  all blocking whisper.cpp calls.
//
//  UtteranceSegmenter decides what to decode and when (utterances, partial
//  previews, finals); the worker decodes, picks the language, keeps the
//  session's prompt context and reports the text.
//
//  Keeping up: a decode blocks the worker for a while (whisper always encodes a
//  full 30 s window), and audio queues up meanwhile.  The segmenter asks
//  partialsAllowed() before each preview, which says no while the worker is
//  behind or the session is ending: only the final text matters then.
// ─────────────────────────────────────────────────────────────────────────────
class WhisperWorker : public QObject
{
    Q_OBJECT
public:
    // `running` and `queuedBytes` belong to the engine, which outlives the worker.
    WhisperWorker(const std::atomic<bool>* running, const std::atomic<qint64>* queuedBytes)
        : m_running(running)
        , m_queuedBytes(queuedBytes)
        , m_segmenter({
              [this]{ return partialsAllowed(); },
              [this](const QByteArray& pcm){ return decodePartial(pcm); },
              [this](const QByteArray& pcm, int voicedMs){ decodeFinal(pcm, voicedMs); },
          })
    {
    }

    ~WhisperWorker() override
    {
        if (m_ctx) {
            whisper_free(m_ctx);
            m_ctx = nullptr;
        }
    }

public slots:
    // `generation` identifies the request; it comes back with the outcome so
    // the engine can ignore a load that a newer one superseded.
    void loadModel(const QString& modelPath, int generation)
    {
        if (m_ctx) {
            whisper_free(m_ctx);
            m_ctx = nullptr;
        }
        m_segmenter.discardUtterance();
        m_context.clear();

        whisper_context_params cparams = whisper_context_default_params();
        cparams.use_gpu = false;   // CPU-only build

        m_ctx = whisper_init_from_file_with_params(
            modelPath.toUtf8().constData(), cparams);

        if (m_ctx)
            emit modelLoaded(generation);
        else
            emit modelLoadFailed(generation,
                                 tr("Failed to load speech model: %1").arg(modelPath));
    }

    void setLanguage(const QString& lang)
    {
        m_language.setSetting(lang);
    }

    void setDecodeOptions(const WhisperDecodeOptions& options)
    {
        m_decode = options;
        m_decode.beamSize = qBound(1, options.beamSize, 8);
        if (!m_decode.useContext)
            m_context.clear();
    }

    // A buffer of contiguous mono / 16 kHz / 16-bit PCM from AudioCapture.
    void process(const QByteArray& pcm)
    {
        if (m_ctx) {
            m_currentBytes = int(pcm.size());
            m_segmenter.push(pcm);
        }
        // Always: keeps the engine's in-flight byte count honest.
        emit chunkDone(int(pcm.size()));
    }

    // End of a dictation session: finalize whatever utterance is still open
    // (the user often stops within a moment of the last word, before the
    // silence gap would have finalized it), then start clean.
    void flush()
    {
        m_segmenter.endSession();
        m_context.clear();         // the next session may be in another document
        m_language.endSession();   // ...or in another language
        emit flushed();
    }

signals:
    void modelLoaded(int generation);
    void modelLoadFailed(int generation, const QString& message);
    void errorOccurred(const QString& message);
    void partialTranscript(const QString& text);
    void finalTranscript(const QString& text);
    void chunkDone(int bytes);
    void flushed();

private:
    static constexpr int kMaxPartialLagMs = 300;   // skip partials when further behind
    static constexpr int kMaxContextChars = 300;   // ≈ 70 tokens of earlier text as prompt

    // Whether to spend a decode on a partial now.  m_currentBytes is the buffer
    // being processed; anything queued beyond it is audio we are behind on.
    bool partialsAllowed() const
    {
        if (!m_running->load())
            return false;   // session ending: only the final matters
        const qint64 behind = m_queuedBytes->load() - m_currentBytes;
        return behind <= 0 || msIn(behind) <= kMaxPartialLagMs;
    }

    // Returns the decode time in ms, which spaces the segmenter's partials.
    int decodePartial(const QByteArray& pcm)
    {
        QElapsedTimer cost;
        cost.start();
        const QString t = transcribe(pcm, /*partial*/ true, 0);
        if (!t.isEmpty())
            emit partialTranscript(t);
        return int(cost.elapsed());
    }

    void decodeFinal(const QByteArray& pcm, int voicedMs)
    {
        const QString t = transcribe(pcm, /*partial*/ false, voicedMs);
        if (!t.isEmpty()) {
            emit finalTranscript(t);
            rememberContext(t);
        }
    }

    // Keep the session's most recent text, cut at a word boundary, to prompt
    // the next decode: whisper then continues the same sentence, names and
    // style instead of starting each utterance cold.
    void rememberContext(const QString& text)
    {
        if (!m_decode.useContext)
            return;
        m_context = m_context.isEmpty() ? text : m_context + QLatin1Char(' ') + text;
        if (m_context.size() > kMaxContextChars) {
            const int cut   = int(m_context.size()) - kMaxContextChars;
            const int space = int(m_context.indexOf(QLatin1Char(' '), cut));
            m_context = m_context.mid(space >= 0 ? space + 1 : cut);
        }
    }

    // Language for this decode (see LanguagePolicy).  Returns a whisper code, or
    // "auto" to let whisper detect when nothing is known yet.
    QString chooseLanguage(const std::vector<float>& samples, bool partial, int voicedMs)
    {
        if (!whisper_is_multilingual(m_ctx))
            return QStringLiteral("en");          // English-only model
        if (partial || !m_language.needsDetection()) {
            const QString lang = m_language.current();
            return lang.isEmpty() ? QStringLiteral("auto") : lang;
        }
        float probability = 0.0f;
        const QString detected = detectLanguage(samples, &probability);
        const QString lang = m_language.chooseForFinal(detected, probability, voicedMs);
        return lang.isEmpty() ? QStringLiteral("auto") : lang;
    }

    // Whisper's most likely language for `samples`, or empty on failure.
    QString detectLanguage(const std::vector<float>& samples, float* probability)
    {
        const int threads = decodeThreads();
        if (whisper_pcm_to_mel(m_ctx, samples.data(), int(samples.size()), threads) != 0)
            return {};
        std::vector<float> probs(size_t(whisper_lang_max_id()) + 1, 0.0f);
        const int id = whisper_lang_auto_detect(m_ctx, 0, threads, probs.data());
        if (id < 0)
            return {};
        *probability = probs[size_t(id)];
        return QString::fromLatin1(whisper_lang_str(id));
    }

    // `partial`: a quick single-segment preview; otherwise the final text, for
    // an utterance with `voicedMs` of speech.
    QString transcribe(const QByteArray& pcm, bool partial, int voicedMs)
    {
        const int n = int(pcm.size() / PcmFormat::kBytesPerSample);
        if (n <= 0 || !m_ctx)
            return {};

        // int16 LE → float32 in [-1, 1].
        std::vector<float> f(n);
        for (int i = 0; i < n; ++i)
            f[i] = PcmFormat::sampleAt(pcm.constData(), i);

        // Beam search only for finals: partials are a throwaway preview, and
        // decoding them quickly is what keeps the worker from falling behind.
        const bool beam = !partial && m_decode.beamSize > 1;
        whisper_full_params p = whisper_full_default_params(
            beam ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY);
        if (beam)
            p.beam_search.beam_size = m_decode.beamSize;
        p.n_threads        = decodeThreads();
        p.print_progress   = false;
        p.print_realtime   = false;
        p.print_special    = false;
        p.print_timestamps = false;
        p.no_timestamps    = true;
        p.single_segment   = partial;
        p.no_context       = true;     // context comes only from the prompt below
        p.translate        = false;
        p.suppress_blank   = true;

        // Keep the language bytes alive for the duration of the call.
        const QByteArray lang = chooseLanguage(f, partial, voicedMs).toUtf8();
        p.language = lang.constData();
        const QByteArray prompt = m_decode.useContext ? m_context.toUtf8() : QByteArray();
        if (!prompt.isEmpty())
            p.initial_prompt = prompt.constData();

        if (whisper_full(m_ctx, p, f.data(), n) != 0) {
            emit errorOccurred(tr("Speech recognition failed."));
            return {};
        }

        QString text;
        const int segs = whisper_full_n_segments(m_ctx);
        for (int i = 0; i < segs; ++i)
            text += QString::fromUtf8(whisper_full_get_segment_text(m_ctx, i));
        // Drop captions whisper writes for non-speech sounds ("(clapping)").
        return NonSpeechFilter::clean(text);
    }

    const std::atomic<bool>*   m_running;       // engine's session flag
    const std::atomic<qint64>* m_queuedBytes;   // engine's in-flight audio

    whisper_context*     m_ctx = nullptr;
    LanguagePolicy       m_language;      // fixed setting, or per-session detection
    WhisperDecodeOptions m_decode;
    QString              m_context;       // this session's recent final text
    int                  m_currentBytes = 0;   // size of the buffer being processed
    UtteranceSegmenter   m_segmenter;     // after the members its handlers use
};

// ─────────────────────────────────────────────────────────────────────────────
//  WhisperSttEngine
// ─────────────────────────────────────────────────────────────────────────────
namespace {
// Run `call` on the worker's thread.  Calls queued this way run in the order
// they were queued, so a flush always runs after the audio fed before it.
template <typename Call>
void onWorker(WhisperWorker* worker, Call&& call)
{
    QMetaObject::invokeMethod(worker, std::forward<Call>(call), Qt::QueuedConnection);
}
} // namespace

WhisperSttEngine::WhisperSttEngine(QObject* parent)
    : SttEngine(parent)
    , m_thread(new QThread(this))
{
    // Created here, not in the initializer list, so the atomics it points at are
    // already initialized.
    m_worker = new WhisperWorker(&m_running, &m_queuedBytes);
    m_worker->moveToThread(m_thread);
    // Worker is destroyed by the thread on shutdown (canonical QThread pattern).
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    // Engine → worker calls go through onWorker(), above.
    // Worker → engine: update state and re-emit on the owning thread.
    // A load's outcome counts only if no newer loadModel() came after it: the
    // worker answers every request in turn, so an older model can report in
    // after a newer one was asked for.
    connect(m_worker, &WhisperWorker::modelLoaded, this, [this](int generation){
        if (generation != m_loadGeneration)
            return;
        m_modelLoaded.store(true);
        emit modelLoaded();
    });
    connect(m_worker, &WhisperWorker::modelLoadFailed,
            this, [this](int generation, const QString& message){
        if (generation != m_loadGeneration)
            return;
        emit modelLoadFailed(message);
    });
    connect(m_worker, &WhisperWorker::errorOccurred,
            this, &WhisperSttEngine::errorOccurred);
    connect(m_worker, &WhisperWorker::partialTranscript,
            this, &WhisperSttEngine::partialTranscript);
    connect(m_worker, &WhisperWorker::finalTranscript,
            this, &WhisperSttEngine::finalTranscript);
    connect(m_worker, &WhisperWorker::chunkDone, this, [this](int bytes){
        m_queuedBytes.fetch_sub(bytes);
    });
    // The session's trailing finalTranscript (if any) was queued before this,
    // so stopped() follows it, as the SttEngine contract promises.
    connect(m_worker, &WhisperWorker::flushed,
            this, &WhisperSttEngine::stopped);

    m_thread->start();
}

WhisperSttEngine::~WhisperSttEngine()
{
    // Thread teardown also runs the worker's deferred deletion, which frees the
    // whisper_context in ~WhisperWorker.
    m_thread->quit();
    m_thread->wait();
}

void WhisperSttEngine::loadModel(const QString& modelPath)
{
    m_modelLoaded.store(false);
    const int generation = ++m_loadGeneration;
    onWorker(m_worker, [w = m_worker, modelPath, generation] {
        w->loadModel(modelPath, generation);
    });
}

void WhisperSttEngine::setLanguage(const QString& lang)
{
    onWorker(m_worker, [w = m_worker, lang] { w->setLanguage(lang); });
}

void WhisperSttEngine::setDecodeOptions(const WhisperDecodeOptions& options)
{
    m_decode = options;
    onWorker(m_worker, [w = m_worker, options] { w->setDecodeOptions(options); });
}

int WhisperSttEngine::queuedMs() const
{
    return msIn(m_queuedBytes.load());
}

int WhisperSttEngine::droppedMs() const
{
    return msIn(m_droppedBytes.load());
}

void WhisperSttEngine::start()
{
    if (!m_modelLoaded.load()) {
        emit errorOccurred(tr("Cannot start: speech model is not loaded yet."));
        return;
    }
    if (m_running.exchange(true))
        return;   // already running
    m_warnedDropThisSession = false;
    emit started();
}

void WhisperSttEngine::stop()
{
    if (!m_running.exchange(false))
        return;
    // Audio already queued is still processed; the flush then finalizes any
    // open utterance and the worker answers with flushed() → stopped().
    onWorker(m_worker, [w = m_worker] { w->flush(); });
}

void WhisperSttEngine::feedAudio(const QByteArray& pcm)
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
        if (!m_warnedDropThisSession) {
            m_warnedDropThisSession = true;
            qWarning("TrackType STT: recognizer is more than %d s behind; dropping "
                     "audio. Try a smaller/faster speech model.", kMaxBacklogMs / 1000);
        }
        return;
    }
    m_queuedBytes.fetch_add(pcm.size());
    onWorker(m_worker, [w = m_worker, pcm] { w->process(pcm); });
}

#include "whisperengine.moc"
