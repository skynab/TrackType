#pragma once

#include "sttengine.h"
#include <QString>
#include <atomic>

QT_BEGIN_NAMESPACE
class QThread;
QT_END_NAMESPACE

class WhisperWorker;   // defined in whisperengine.cpp

// How whisper decodes; tests/tst_dictationeval can override both to compare.
//
// Beam search for the final text was never worse than greedy in the eval and
// was somewhat better with background noise, for ~4% more CPU and ~0.3 s more
// before the last text after stopping.  Prompting with the session's earlier
// text made casing more consistent but sometimes copied words from the
// previous utterance into the next, so it is off.
struct WhisperDecodeOptions
{
    int  beamSize   = 5;       // final text only; 1 = greedy (with temperature fallback)
    bool useContext = false;   // prompt each decode with this session's earlier text
};

// SttEngine backed by whisper.cpp.  All model loading and inference run on a
// dedicated worker thread so neither audio capture nor the UI ever block on the
// (CPU-heavy) recognizer.  feedAudio() hands PCM to the worker via a queued
// connection; transcripts come back as queued signals on the owning thread.
class WhisperSttEngine : public SttEngine
{
    Q_OBJECT
public:
    explicit WhisperSttEngine(QObject* parent = nullptr);
    ~WhisperSttEngine() override;

    void loadModel(const QString& modelPath) override;
    bool isModelLoaded() const override { return m_modelLoaded.load(); }
    bool isRunning() const override     { return m_running.load(); }
    void setLanguage(const QString& lang) override;

    void setDecodeOptions(const WhisperDecodeOptions& options);
    WhisperDecodeOptions decodeOptions() const { return m_decode; }

    // Audio handed to the worker and not yet processed, in milliseconds.  Lets a
    // caller (the dictation eval) feed faster than real time without dropping.
    int queuedMs() const;

    // Audio discarded since construction because the recognizer was already
    // kMaxBacklogMs behind.  Non-zero means speech never reached whisper.
    int droppedMs() const;

public slots:
    void start() override;
    void stop() override;
    void feedAudio(const QByteArray& pcm) override;

signals:
    // Internal: marshalled to the worker thread via queued connections.
    void requestLoadModel(const QString& modelPath);
    void requestProcess(const QByteArray& pcm);
    void requestSetLanguage(const QString& lang);
    void requestFlush();
    void requestSetDecodeOptions(int beamSize, bool useContext);

private:
    // Most process() calls are cheap (VAD only), but a decode blocks the worker
    // for up to a second or more, and audio queues up meanwhile.  The backlog is
    // allowed to grow to this much audio before buffers are dropped, which only
    // happens if the model is persistently slower than real time (this is live
    // dictation, so beyond that, latency matters more than completeness).
    static constexpr int kMaxBacklogMs = 10000;

    QThread*             m_thread = nullptr;
    WhisperWorker*       m_worker = nullptr;
    std::atomic<bool>    m_modelLoaded{false};
    std::atomic<bool>    m_running{false};
    std::atomic<qint64>  m_queuedBytes{0};    // read by the worker too
    std::atomic<qint64>  m_droppedBytes{0};
    bool                 m_warnedDropThisSession = false;
    WhisperDecodeOptions m_decode;
};
