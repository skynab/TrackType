#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <deque>

#include "transcriptprocessor.h"
#include "typedtext.h"

class PcmSource;
class SttEngine;
class TextSink;

// ─────────────────────────────────────────────────────────────────────────────
//  DictationController — one dictation session, from microphone to typed text:
//
//      PcmSource → SttEngine → TranscriptProcessor → TextSink
//
//  It owns the session's state (dictating, paused, what recognition is doing);
//  TypedText keeps what is on screen: the live partial, which the next partial
//  or the final replaces, and the last committed text, for undo.  Of the model
//  it knows only whether one is loaded (isReady()): how far a model download or
//  load has come, and why it failed, is AppController's.
//
//  No GUI.  The toolbar, tray and hotkey call start()/stop()/togglePause()/
//  undoLastInjection() and show status(); tests drive it with fakes.  The
//  source, engine and sink are borrowed and must outlive the controller.
//
//  Model files are found or downloaded elsewhere; loadModel() hands the path on.
// ─────────────────────────────────────────────────────────────────────────────
class DictationController : public QObject
{
    Q_OBJECT
public:
    // What the session is doing, for the toolbar's status dot and the tray.
    enum class Status {
        Idle,           // not dictating (whether or not a model is loaded)
        Listening,      // dictating, waiting for speech
        Transcribing,   // dictating, an utterance is being recognized
        Injecting,      // dictating, text was just typed (briefly)
        Paused,         // dictating, but recognized text is not typed
    };
    Q_ENUM(Status)

    DictationController(PcmSource* source, SttEngine* engine, TextSink* sink,
                        QObject* parent = nullptr);
    ~DictationController() override;   // closes the source if dictating

    bool   isReady() const     { return m_modelReady; }   // a model is loaded: a session can start
    bool   isDictating() const { return m_dictating; }
    bool   isPaused() const    { return m_dictating && m_session.paused; }
    bool   canUndo() const     { return m_typed.canUndo(); }
    // Worked out from the above, so it cannot disagree with them.
    Status status() const;

    // Settings.  Live partials are typed only when the sink can retract them
    // reliably (keystroke mode), which the caller decides.
    void setInjectPartials(bool enabled)                 { m_injectPartials = enabled; }
    void setAutoFormat(bool enabled)                     { m_session.processor.setAutoFormat(enabled); }
    void setInlineCommands(bool enabled)                 { m_session.processor.setInlineCommands(enabled); }
    void setCommands(const QMap<QString, QString>& cmds) { m_session.processor.setCommands(cmds); }

    // Load (or switch to) the speech model at `path`.  A running session is
    // stopped first; isReady() is false until the engine reports the model
    // loaded, or stays false (with modelLoadFailed()) if it could not be.
    void loadModel(const QString& path);

public slots:
    // Start a session: opens the source and starts recognition.  Does nothing
    // unless isReady() and not already dictating; if the sink cannot type
    // (what is said would be lost) or the source cannot open, errorOccurred()
    // is emitted and the session does not start.
    void start();
    // End the session.  The engine still delivers the utterance that was open,
    // and it is typed (unless paused) after stop() returns, by this session's
    // rules even if start() is called again before the engine's stopped().
    void stop();
    // Stop typing recognized text, keeping recognition running.  Dictating only.
    void togglePause();
    // Delete the last committed text, if it can be.  A live partial after it is
    // deleted too, until the next partial or the final types it again.
    // errorOccurred() if the sink could not.
    void undoLastInjection();

signals:
    // status() changed.
    void statusChanged(DictationController::Status status);
    // isReady() changed: a model was loaded, or the one in use is going.
    void readyChanged(bool ready);
    // A problem to show the user (microphone, recognizer, or a final or an
    // undo that could not be typed; the session goes on after those).
    void errorOccurred(const QString& message);
    // The model could not be loaded; isReady() is false.  Human-readable.
    void modelLoadFailed(const QString& message);
    // Text to preview near the toolbar; empty hides the preview.
    void previewChanged(const QString& text);
    void undoAvailableChanged(bool available);
    // `text` was dictated: typed, or meant to be and could not (not while
    // paused).
    void textDictated(const QString& text);

private:
    void onModelLoaded();
    void onModelLoadFailed(const QString& message);
    void onCaptureError(const QString& message);
    void onPartial(const QString& raw);
    void onFinal(const QString& raw);
    void onStopped();
    void endSession();
    void setReady(bool ready);
    // Run `change`, then send statusChanged() if status() is not what it was.
    template <typename Change> void changeStatus(Change&& change);
    void setActivity(Status activity);
    // Run `change` on m_typed, then send undoAvailableChanged() if canUndo() is
    // not what it was.  Returns what `change` does: why it could not type.
    template <typename Change> QString changeTyped(Change&& change);
    void reportTypingFailure(const QString& message);

    // How long "Injecting" shows before falling back to "Listening".
    static constexpr int kInjectingMs = 150;

    PcmSource* m_source;
    SttEngine* m_engine;
    TextSink*  m_sink;

    // What a session needs to type its finals: they go by its own formatting,
    // and are not typed if it was paused.
    struct Session
    {
        TranscriptProcessor processor;   // recognition → text to type
        bool paused = false;
    };

    // The current session, or the last one while not dictating.
    Session m_session;
    // Sessions that ended while the engine was running, oldest first, each
    // until its stopped().  The engine finalizes the utterance that was open
    // after stop() returns, and a new session may have started by then: every
    // final before a session's stopped() is that session's, and every partial
    // before it is stale.
    std::deque<Session> m_ending;
    // What is on screen, whichever session typed it.
    TypedText m_typed;

    bool   m_modelReady     = false;
    bool   m_dictating      = false;
    bool   m_injectPartials = false;
    // What recognition is doing while dictating and not paused: Listening,
    // Transcribing or Injecting.
    Status m_activity = Status::Listening;
};
