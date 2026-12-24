#pragma once

#include <QObject>
#include <QByteArray>
#include <QString>
#include <QStringList>

// ─────────────────────────────────────────────────────────────────────────────
//  SttEngine — the recognizer as DictationController drives it: a model to
//  load, a session to start and stop, audio in and text out, all without
//  blocking the caller.
//
//  ThreadedSttEngine is the real one: a RecognitionSession on its own thread
//  over any SpeechDecoder.  A different recognizer is a SpeechDecoder handed to
//  it (as WhisperSttEngine does with whisper.cpp), not a new SttEngine.  Tests
//  of the session use a fake SttEngine that answers on demand.
//
//  Audio contract: feedAudio() expects the same PCM that AudioCapture produces —
//  the pipeline format in pcmformat.h (mono, 16 kHz, signed 16-bit
//  little-endian).  A backend that needs a different rate or sample format must
//  convert internally.
//
//  Threading: an implementation may run recognition on a worker thread.  Signals
//  are delivered to the thread that owns the SttEngine (normal Qt queued
//  connections); the public methods are expected to be invoked from that same
//  owning thread, except feedAudio(), which may be called from any one thread,
//  so audio need not pass through a busy UI thread.
// ─────────────────────────────────────────────────────────────────────────────
class SttEngine : public QObject
{
    Q_OBJECT
public:
    explicit SttEngine(QObject* parent = nullptr) : QObject(parent) {}
    ~SttEngine() override = default;

    // ── Model lifecycle ───────────────────────────────────────
    // Begin loading the recognition model from `modelPath` (a file or directory;
    // interpretation is backend-specific).  Loading may be asynchronous: the
    // outcome is reported via modelLoaded() on success or modelLoadFailed() on
    // failure.  A later loadModel() supersedes an earlier one still loading,
    // whose outcome is then never reported: only the latest request is
    // answered.  Calling start() before the model is ready is an error.
    virtual void loadModel(const QString& modelPath) = 0;

    // True once a model is loaded and the engine is ready to recognize.
    virtual bool isModelLoaded() const = 0;

    // True between a successful start() and the matching stop().
    virtual bool isRunning() const = 0;

    // Set the recognition language (a whisper language code such as "en"/"fr", or
    // "auto" to detect).  An English-only model decodes English whatever this says.
    virtual void setLanguage(const QString& lang) = 0;

    // Names and terms to expect, so that they are spelled this way (most
    // important first: there is room for a few dozen).
    virtual void setVocabulary(const QStringList& terms) = 0;

public slots:
    // Begin a recognition session.  Requires a loaded model: before one is
    // ready, errorOccurred() is emitted (before start() returns) and
    // isRunning() stays false.  Idempotent.
    virtual void start() = 0;

    // End the recognition session, flushing any buffered audio so a trailing
    // finalTranscript() may still be emitted before stopped().
    virtual void stop() = 0;

    // Feed one buffer/window of PCM (mono / 16 kHz / 16-bit) into the recognizer.
    // Ignored when the engine is not running.  Callable from another thread than
    // the owner's, but not at the same time as stop(): silence the caller first,
    // or a late buffer could land in the next session.
    virtual void feedAudio(const QByteArray& pcm) = 0;

signals:
    // Interim, still-changing hypothesis for the in-progress utterance.  May be
    // emitted repeatedly and superseded before the matching finalTranscript().
    void partialTranscript(const QString& text);

    // Stable, finalized text for a completed utterance/segment.  Every utterance
    // that sent a partialTranscript() ends with one, empty if there turned out
    // to be nothing to type (only noise, or it could not be decoded).
    void finalTranscript(const QString& text);

    // loadModel() completed successfully; the engine is now ready.
    void modelLoaded();

    // loadModel() failed; no model is loaded.  `message` is human-readable.
    void modelLoadFailed(const QString& message);

    // The session that stop() ended is done: its last finalTranscript(), if
    // any, came before this.
    void stopped();

    // A problem while recognizing.  `message` is human-readable so the UI can
    // surface it directly.  (Model loading reports through modelLoadFailed().)
    void errorOccurred(const QString& message);
};
