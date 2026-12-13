#include "whisperengine.h"

#include "audiocapture.h"   // kSampleRate / kBytesPerSample (PCM contract)
#include "languagepolicy.h"
#include "nonspeechfilter.h"
#include "speechdetector.h"
#include "whisper.h"

#include <QElapsedTimer>
#include <QThread>
#include <QString>
#include <climits>
#include <cmath>
#include <vector>

namespace {
// Convert a byte count of the capture format to milliseconds.
inline int bytesToMs(int bytes)
{
    const int bytesPerMs =
        AudioCapture::kSampleRate * AudioCapture::kChannelCount
        * AudioCapture::kBytesPerSample / 1000;   // 32 bytes/ms at 16k mono s16
    return bytesPerMs > 0 ? bytes / bytesPerMs : 0;
}

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
//  WhisperWorker — lives on the worker QThread; owns the whisper_context and runs
//  all blocking whisper.cpp calls.
//
//  Segmentation strategy (reduces whisper's chunked lag):
//   * SpeechDetector marks 20 ms frames as speech against an adaptive noise
//     floor, which splits the contiguous PCM stream into utterances.  The
//     300 ms before speech is detected is kept as a lead-in, so a soft first
//     sound below the threshold is not cut off.
//   * While speech continues, the growing utterance is re-decoded periodically
//     and emitted as partialTranscript (live, may change).
//   * After a short run of silence the utterance is finalized: decoded once more
//     and emitted as finalTranscript, then the buffer is reset.
//   * stop() queues a flush() behind any pending audio, so an utterance still
//     open when dictation stops is finalized rather than carried into the next
//     session.
//
//  Keeping up: a decode blocks the worker for a while (whisper always encodes a
//  full 30 s window), and audio queues up meanwhile.  Partials are only a
//  preview, so they are skipped while the worker is behind or the session is
//  ending, and they are spaced by at least twice the last partial's decode
//  time, so previews never take more than about half the CPU.  On a fast
//  machine or a small model that is every 0.8 s of speech; with a larger model
//  on a slower CPU, previews come less often instead of the final text lagging.
// ─────────────────────────────────────────────────────────────────────────────
class WhisperWorker : public QObject
{
    Q_OBJECT
public:
    // `running` and `queuedBytes` belong to the engine, which outlives the worker.
    WhisperWorker(const std::atomic<bool>* running, const std::atomic<qint64>* queuedBytes)
        : m_running(running), m_queuedBytes(queuedBytes)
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
    void loadModel(const QString& modelPath)
    {
        if (m_ctx) {
            whisper_free(m_ctx);
            m_ctx = nullptr;
        }
        resetUtterance();
        m_context.clear();

        whisper_context_params cparams = whisper_context_default_params();
        cparams.use_gpu = false;   // CPU-only build

        m_ctx = whisper_init_from_file_with_params(
            modelPath.toUtf8().constData(), cparams);

        if (m_ctx)
            emit modelLoaded();
        else
            emit errorOccurred(tr("Failed to load speech model: %1").arg(modelPath));
    }

    void setLanguage(const QString& lang)
    {
        m_language.setSetting(lang);
    }

    void setDecodeOptions(int beamSize, bool useContext)
    {
        m_beamSize   = qBound(1, beamSize, 8);
        m_useContext = useContext;
        if (!m_useContext)
            m_context.clear();
    }

    // A buffer of contiguous mono / 16 kHz / 16-bit PCM from AudioCapture.
    void process(const QByteArray& pcm)
    {
        if (m_ctx)
            ingest(pcm);
        // Always: keeps the engine's in-flight byte count honest.
        emit chunkDone(int(pcm.size()));
    }

    // End of a dictation session: finalize whatever utterance is still open
    // (the user often stops within a moment of the last word, before the
    // silence gap would have finalized it), then start clean.
    void flush()
    {
        if (m_ctx && m_inSpeech)
            finalizeUtterance();
        resetUtterance();
        m_preRoll.clear();               // audio from before this session ended
        m_detector.discardPending();     // keeps the noise history: same room
        m_context.clear();   // the next session may be in another document
        m_language.endSession();   // ...or in another language
        emit flushed();
    }

signals:
    void modelLoaded();
    void errorOccurred(const QString& message);
    void partialTranscript(const QString& text);
    void finalTranscript(const QString& text);
    void chunkDone(int bytes);
    void flushed();

private:
    // Segmentation tunables.
    // Trailing silence that ends an utterance.  0.7 s split sentences at
    // commas and breaths; 1.0 s had the fewest errors in the dictation eval
    // (1.2 s was no better).  Stopping dictation flushes at once regardless.
    static constexpr int   kFinalizeSilenceMs = 1000;
    static constexpr int   kPreRollMs         = 300;    // lead-in kept before speech
    static constexpr int   kMinVoicedMs       = 100;    // less speech than this: a click, not words
    static constexpr int   kPartialIntervalMs = 800;    // min gap between partials
    static constexpr int   kMaxPartialIntervalMs = 10000; // cap for slow models
    static constexpr int   kMaxUtteranceMs    = 20000;  // force finalize past this
    static constexpr int   kMinUtteranceMs    = 300;    // ignore sub-blips
    static constexpr int   kMaxPartialLagMs   = 300;    // skip partials when further behind
    static constexpr int   kMaxContextChars   = 300;    // ≈ 70 tokens of earlier text as prompt

    // Whether to spend a decode on a partial now.  `currentBytes` is the buffer
    // being processed; anything queued beyond it is audio we are behind on.
    bool partialsAllowed(int currentBytes) const
    {
        if (!m_running->load())
            return false;   // session ending: only the final matters
        const qint64 behind = m_queuedBytes->load() - currentBytes;
        return behind <= 0 || bytesToMs(int(qMin<qint64>(behind, INT_MAX))) <= kMaxPartialLagMs;
    }

    void resetUtterance()
    {
        m_utter.clear();
        m_inSpeech       = false;
        m_silenceMs      = 0;
        m_voicedMs       = 0;
        m_msSincePartial = 0;
    }

    int utteranceMs() const { return bytesToMs(int(m_utter.size())); }

    void ingest(const QByteArray& pcm)
    {
        for (const SpeechDetector::Frame& frame : m_detector.push(pcm))
            ingestFrame(frame, int(pcm.size()));
    }

    void ingestFrame(const SpeechDetector::Frame& frame, int bufferBytes)
    {
        constexpr int durMs = SpeechDetector::kFrameMs;

        if (frame.speech) {
            if (!m_inSpeech) {
                m_utter = m_preRoll;   // start with the lead-in
                m_preRoll.clear();
            }
            m_inSpeech  = true;
            m_silenceMs = 0;
            m_voicedMs += durMs;
            m_utter.append(frame.pcm);
            m_msSincePartial += durMs;

            // A skipped partial stays due, so it runs as soon as we catch up.
            if (m_msSincePartial >= m_partialIntervalMs && partialsAllowed(bufferBytes)) {
                QElapsedTimer cost;
                cost.start();
                const QString t = transcribe(m_utter, /*singleSegment*/ true);
                if (!t.isEmpty())
                    emit partialTranscript(t);
                m_msSincePartial = 0;
                m_partialIntervalMs = qBound(kPartialIntervalMs, int(2 * cost.elapsed()),
                                             kMaxPartialIntervalMs);
            }
            if (utteranceMs() >= kMaxUtteranceMs)
                finalizeUtterance();
        } else if (m_inSpeech) {
            // Keep a little trailing silence — it helps whisper close the segment.
            m_utter.append(frame.pcm);
            m_silenceMs += durMs;
            if (m_silenceMs >= kFinalizeSilenceMs)
                finalizeUtterance();
        } else {
            // Idle: keep the most recent audio as the next utterance's lead-in.
            m_preRoll.append(frame.pcm);
            const int maxBytes = kPreRollMs * SpeechDetector::kFrameBytes / durMs;
            if (m_preRoll.size() > maxBytes)
                m_preRoll.remove(0, int(m_preRoll.size()) - maxBytes);
        }
    }

    void finalizeUtterance()
    {
        // Skip blips (a click, a bump) that are not words: whisper would only
        // invent text for them.
        if (utteranceMs() >= kMinUtteranceMs && m_voicedMs >= kMinVoicedMs) {
            const QString t = transcribe(m_utter, /*singleSegment*/ false);
            if (!t.isEmpty()) {
                emit finalTranscript(t);
                rememberContext(t);
            }
        }
        resetUtterance();
    }

    // Keep the session's most recent text, cut at a word boundary, to prompt
    // the next decode: whisper then continues the same sentence, names and
    // style instead of starting each utterance cold.
    void rememberContext(const QString& text)
    {
        if (!m_useContext)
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
    QString chooseLanguage(const std::vector<float>& samples, bool partial)
    {
        if (!whisper_is_multilingual(m_ctx))
            return QStringLiteral("en");          // English-only model
        if (partial || !m_language.needsDetection()) {
            const QString lang = m_language.current();
            return lang.isEmpty() ? QStringLiteral("auto") : lang;
        }
        float probability = 0.0f;
        const QString detected = detectLanguage(samples, &probability);
        const QString lang = m_language.chooseForFinal(detected, probability, m_voicedMs);
        return lang.isEmpty() ? QStringLiteral("auto") : lang;
    }

    // Whisper's most likely language for `samples`, or empty on failure.
    QString detectLanguage(const std::vector<float>& samples, float* probability)
    {
        const int threads = qBound(1, QThread::idealThreadCount(), 8);
        if (whisper_pcm_to_mel(m_ctx, samples.data(), int(samples.size()), threads) != 0)
            return {};
        std::vector<float> probs(size_t(whisper_lang_max_id()) + 1, 0.0f);
        const int id = whisper_lang_auto_detect(m_ctx, 0, threads, probs.data());
        if (id < 0)
            return {};
        *probability = probs[size_t(id)];
        return QString::fromLatin1(whisper_lang_str(id));
    }

    QString transcribe(const QByteArray& pcm, bool singleSegment)
    {
        const int n = int(pcm.size() / AudioCapture::kBytesPerSample);
        if (n <= 0 || !m_ctx)
            return {};

        // int16 LE → float32 in [-1, 1].
        const auto* s = reinterpret_cast<const qint16*>(pcm.constData());
        std::vector<float> f(n);
        for (int i = 0; i < n; ++i)
            f[i] = s[i] / 32768.0f;

        // Beam search only for finals: partials are a throwaway preview, and
        // decoding them quickly is what keeps the worker from falling behind.
        const bool beam = !singleSegment && m_beamSize > 1;
        whisper_full_params p = whisper_full_default_params(
            beam ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY);
        if (beam)
            p.beam_search.beam_size = m_beamSize;
        p.n_threads        = qBound(1, QThread::idealThreadCount(), 8);
        p.print_progress   = false;
        p.print_realtime   = false;
        p.print_special    = false;
        p.print_timestamps = false;
        p.no_timestamps    = true;
        p.single_segment   = singleSegment;
        p.no_context       = true;     // context comes only from the prompt below
        p.translate        = false;
        p.suppress_blank   = true;

        // Keep the language bytes alive for the duration of the call.
        const QByteArray lang = chooseLanguage(f, singleSegment).toUtf8();
        p.language = lang.constData();
        const QByteArray prompt = m_useContext ? m_context.toUtf8() : QByteArray();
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

    whisper_context* m_ctx = nullptr;
    LanguagePolicy   m_language;     // fixed setting, or per-session detection
    int              m_beamSize   = WhisperDecodeOptions().beamSize;
    bool             m_useContext = WhisperDecodeOptions().useContext;
    QString          m_context;      // this session's recent final text

    SpeechDetector m_detector;
    QByteArray m_preRoll;          // recent idle audio, the next lead-in
    QByteArray m_utter;            // current utterance PCM (contiguous)
    bool       m_inSpeech       = false;
    int        m_silenceMs      = 0;
    int        m_voicedMs       = 0;   // speech frames in the current utterance
    int        m_msSincePartial = 0;
    int        m_partialIntervalMs = kPartialIntervalMs;   // adapts to decode cost
};

// ─────────────────────────────────────────────────────────────────────────────
//  WhisperSttEngine
// ─────────────────────────────────────────────────────────────────────────────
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

    // Engine → worker (queued across threads, so delivered in emission order:
    // a flush always runs after the audio fed before it).
    connect(this, &WhisperSttEngine::requestLoadModel,
            m_worker, &WhisperWorker::loadModel);
    connect(this, &WhisperSttEngine::requestProcess,
            m_worker, &WhisperWorker::process);
    connect(this, &WhisperSttEngine::requestSetLanguage,
            m_worker, &WhisperWorker::setLanguage);
    connect(this, &WhisperSttEngine::requestFlush,
            m_worker, &WhisperWorker::flush);
    connect(this, &WhisperSttEngine::requestSetDecodeOptions,
            m_worker, &WhisperWorker::setDecodeOptions);

    // Worker → engine: update state and re-emit on the owning thread.
    connect(m_worker, &WhisperWorker::modelLoaded, this, [this]{
        m_modelLoaded.store(true);
        emit modelLoaded();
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
    emit requestLoadModel(modelPath);
}

void WhisperSttEngine::setLanguage(const QString& lang)
{
    emit requestSetLanguage(lang);
}

void WhisperSttEngine::setDecodeOptions(const WhisperDecodeOptions& options)
{
    m_decode = options;
    emit requestSetDecodeOptions(options.beamSize, options.useContext);
}

int WhisperSttEngine::queuedMs() const
{
    return bytesToMs(int(qMin<qint64>(m_queuedBytes.load(), INT_MAX)));
}

int WhisperSttEngine::droppedMs() const
{
    return bytesToMs(int(qMin<qint64>(m_droppedBytes.load(), INT_MAX)));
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
    emit requestFlush();
}

void WhisperSttEngine::feedAudio(const QByteArray& pcm)
{
    if (!m_running.load() || !m_modelLoaded.load())
        return;
    // The backlog is bounded by audio duration, not buffer count, so it holds
    // the same amount of speech whatever buffer size the audio backend uses.
    // It only fills if the model is persistently slower than real time.  An
    // empty queue always takes the buffer, however long it is.
    const qint64 maxBytes = qint64(kMaxBacklogMs)
        * AudioCapture::kSampleRate * AudioCapture::kChannelCount
        * AudioCapture::kBytesPerSample / 1000;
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
    emit requestProcess(pcm);
}

#include "whisperengine.moc"
