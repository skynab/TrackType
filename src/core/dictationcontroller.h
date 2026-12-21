#pragma once

#include <QMap>
#include <QObject>
#include <QString>

#include "transcriptprocessor.h"

class PcmSource;
class SttEngine;
class TextSink;

// ─────────────────────────────────────────────────────────────────────────────
//  DictationController — one dictation session, from microphone to typed text:
//
//      PcmSource → SttEngine → TranscriptProcessor → TextSink
//
//  It owns the session's state (model ready, dictating, paused) and the
//  bookkeeping that goes with it: the live partial on screen, which the next
//  partial or the final replaces, and the last committed text, for undo.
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
        Unavailable,    // no speech model loaded (yet): cannot start
        NoModel,        // the model failed to load: cannot start until one does
        Ready,          // model loaded, not dictating
        Listening,      // dictating, waiting for speech
        Transcribing,   // dictating, an utterance is being recognized
        Injecting,      // dictating, text was just typed (briefly)
        Paused,         // dictating, but recognized text is not typed
    };
    Q_ENUM(Status)

    DictationController(PcmSource* source, SttEngine* engine, TextSink* sink,
                        QObject* parent = nullptr);

    bool   isReady() const     { return m_modelReady; }   // a session can start
    bool   isDictating() const { return m_dictating; }
    bool   isPaused() const    { return m_dictating && m_paused; }
    bool   canUndo() const     { return m_lastInjectedLen > 0; }
    Status status() const      { return m_status; }

    // Settings.  Live partials are typed only when the sink can retract them
    // reliably (keystroke mode), which the caller decides.
    void setInjectPartials(bool enabled)                 { m_injectPartials = enabled; }
    void setAutoFormat(bool enabled)                     { m_processor.setAutoFormat(enabled); }
    void setCommands(const QMap<QString, QString>& cmds) { m_processor.setCommands(cmds); }

    // Load (or switch to) the speech model at `path`.  A running session is
    // stopped first; status() is Unavailable until the engine reports the model
    // loaded, or NoModel (with modelLoadFailed()) if it could not be.
    void loadModel(const QString& path);

public slots:
    // Start a session: opens the source and starts recognition.  Does nothing
    // unless isReady() and not already dictating; if the source cannot open,
    // errorOccurred() is emitted and the session does not start.
    void start();
    // End the session.  The engine still delivers the utterance that was open,
    // and it is typed (unless paused) after stop() returns.
    void stop();
    // Stop typing recognized text, keeping recognition running.  Dictating only.
    void togglePause();
    // Delete the last committed text, if it can be.
    void undoLastInjection();

signals:
    // status() changed (also re-sent when Ready is reasserted).
    void statusChanged(DictationController::Status status);
    // A problem to show the user (microphone or recognizer).
    void errorOccurred(const QString& message);
    // The model could not be loaded; status() is NoModel.  Human-readable.
    void modelLoadFailed(const QString& message);
    // Text to preview near the toolbar; empty hides the preview.
    void previewChanged(const QString& text);
    void undoAvailableChanged(bool available);

private:
    void onModelLoaded();
    void onModelLoadFailed(const QString& message);
    void onCaptureError(const QString& message);
    void onPartial(const QString& raw);
    void onFinal(const QString& raw);
    void endSession();
    void setStatus(Status status);
    void setLastInjected(int length);

    // How long "Injecting" shows before falling back to "Listening".
    static constexpr int kInjectingMs = 150;

    PcmSource* m_source;
    SttEngine* m_engine;
    TextSink*  m_sink;

    TranscriptProcessor m_processor;   // recognition → text to type
    bool   m_modelReady     = false;
    bool   m_dictating      = false;
    bool   m_paused         = false;
    bool   m_injectPartials = false;
    // In Backspace presses (Keystrokes::count), not QChars.
    int    m_pendingPartialLen = 0;    // the live partial on screen
    int    m_lastInjectedLen   = 0;    // the last committed final
    Status m_status = Status::Unavailable;
};
