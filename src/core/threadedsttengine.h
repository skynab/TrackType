#pragma once

#include "recognitionsession.h"   // DecodeOptions
#include "sttengine.h"

#include <QString>
#include <atomic>
#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE
class QThread;
QT_END_NAMESPACE

class SpeechDecoder;
class SttWorker;   // defined in threadedsttengine.cpp

// ─────────────────────────────────────────────────────────────────────────────
//  ThreadedSttEngine — an SttEngine over any SpeechDecoder: a RecognitionSession
//  run on a thread of its own, so neither audio capture nor the UI ever wait on
//  a (CPU-heavy) decode, nor the recognizer on a busy UI: feedAudio() takes audio
//  from any thread, and hands it straight to the worker's.
//
//      feedAudio() ─queued─→ worker thread: RecognitionSession → SpeechDecoder
//      signals    ←─queued─  partial / final text, model loaded or not
//
//  What it adds to the session is the threading and its bookkeeping:
//   * Loading: the loader runs on the worker thread.  Only the latest
//     loadModel() is answered; an older one that finishes later is ignored.
//   * Keeping up: audio waiting for the worker is bounded by duration
//     (kMaxBacklogMs); beyond that buffers are dropped and counted, which only
//     happens if the model is persistently slower than real time.
//   * Stopping: audio already handed over is still decoded, the open
//     utterance is finalized, and stopped() follows its finalTranscript().
//
//  WhisperSttEngine passes a loader that makes WhisperDecoders; tests pass one
//  that makes fakes, so all of the above is tested without a model.
// ─────────────────────────────────────────────────────────────────────────────
class ThreadedSttEngine : public SttEngine
{
    Q_OBJECT
public:
    // The decoder for the model file at `path`, or nullptr if it cannot be
    // loaded.  Called on the worker thread, which then owns the decoder: it is
    // destroyed there, when the next model replaces it or the engine goes.
    using DecoderLoader = std::function<std::unique_ptr<SpeechDecoder>(const QString& path)>;

    explicit ThreadedSttEngine(DecoderLoader loader, QObject* parent = nullptr);
    ~ThreadedSttEngine() override;

    void loadModel(const QString& modelPath) override;
    bool isModelLoaded() const override { return m_modelLoaded.load(); }
    bool isRunning() const override     { return m_running.load(); }
    void setLanguage(const QString& lang) override;
    void setVocabulary(const QStringList& terms) override;

    // How utterances are decoded (the dictation eval compares settings).
    void setDecodeOptions(const DecodeOptions& options);
    DecodeOptions decodeOptions() const { return m_decode; }

    // Audio handed to the worker and not yet processed, in milliseconds.  Lets a
    // caller (the dictation eval) feed faster than real time without dropping.
    int queuedMs() const;

    // Audio discarded since construction because the worker was already
    // kMaxBacklogMs behind.  Non-zero means speech never reached the decoder.
    int droppedMs() const;

    // Most buffers are cheap for the worker (voice detection only), but a
    // decode blocks it for up to a second or more, and audio queues up
    // meanwhile.  The backlog may grow to this much audio before buffers are
    // dropped (this is live dictation: beyond that, latency matters more than
    // completeness).  An empty queue always takes a buffer, however long.
    static constexpr int kMaxBacklogMs = 10000;

public slots:
    void start() override;
    void stop() override;
    void feedAudio(const QByteArray& pcm) override;

private:
    QThread*             m_thread = nullptr;
    SttWorker*           m_worker = nullptr;
    std::atomic<bool>    m_modelLoaded{false};
    std::atomic<bool>    m_running{false};
    std::atomic<qint64>  m_queuedBytes{0};    // added to by feedAudio(), taken from by the worker
    std::atomic<qint64>  m_droppedBytes{0};
    std::atomic<bool>    m_warnedDropThisSession{false};
    int                  m_loadGeneration = 0;   // the latest loadModel() request
    DecodeOptions        m_decode;
};
