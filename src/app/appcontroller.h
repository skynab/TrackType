#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include "appsettings.h"
#include "pcmsource.h"   // AudioInputDevice

QT_BEGIN_NAMESPACE
class QSettings;
QT_END_NAMESPACE

class DictationController;
class ModelProvisioner;
class SttEngine;
class TextSink;
class TranscriptHistory;

// ─────────────────────────────────────────────────────────────────────────────
//  AppController — the app without its windows: the user's settings, applied
//  to the dictation pipeline, and what the controls (Dictate button, tray,
//  hotkey) do.
//
//      settings ─┬─→ PcmSource (microphone)       ─┐
//                ├─→ SttEngine (recognizer)        ├─ DictationController
//                ├─→ TextSink  (focused window)   ─┘
//                └─→ ModelCatalog → ModelProvisioner → the model the engine loads
//
//  It owns the settings in use (always normalized()), the only code that reads
//  and writes them in the settings file, the session (DictationController)
//  and the rules around it: which model to provision and load, what a hotkey
//  press does, when the start/stop cue sounds.
//
//  It is all a window needs: status() and error() (StatusDisplay turns them
//  into the status dot and its text), the state of the session's controls
//  (isReady() ... canUndo()), stateChanged() whenever any of it may have
//  changed, the preview and input-level feeds, the microphones to choose from,
//  and every control's action.  The session itself stays inside.
//
//  No widgets and no user-visible text of its own: MainWindow shows the
//  state, the download dialog and the messages.  The source, engine, sink,
//  provisioner, catalog and settings file are borrowed and must outlive the controller; tests pass
//  fakes and a temporary file.  Application builds the real ones.
// ─────────────────────────────────────────────────────────────────────────────
class AppController : public QObject
{
    Q_OBJECT
public:
    // The settings are loaded from `store` (AppSettings::load) and normalized.
    AppController(PcmSource* source, SttEngine* engine, TextSink* sink,
                  ModelProvisioner* models, const ModelCatalog* catalog,
                  QSettings* store, QObject* parent = nullptr);

    // The settings in use (normalized).
    const AppSettings& settings() const { return m_settings; }

    // What the app is doing: the model's way in, then the session's status.
    enum class Status {
        Starting,      // start() has not been called yet
        Downloading,   // the model file is being downloaded
        Loading,       // the recognizer is loading the model
        NoModel,       // no model: the download or the load failed
        Ready,         // a model is loaded, not dictating
        Listening,     // dictating, waiting for speech
        Transcribing,  // dictating, an utterance is being recognized
        Injecting,     // dictating, text was just typed (briefly)
        Paused,        // dictating, but recognized text is not typed
    };
    Q_ENUM(Status)

    // A session in progress shows as itself, even while a new model downloads.
    // Otherwise a download shows over a loaded model, which still dictates.
    Status status() const;

    // The last problem reported (microphone, model, recognizer or typing), until the
    // status changes; empty when there is none.  Human-readable, as it came.
    QString error() const { return m_error; }

    // The session's controls: a model is loaded (dictating can start), a
    // session is running, typing is paused, the last text can be undone.
    // stateChanged() covers their changes too.
    bool isReady() const;
    bool isDictating() const;
    bool isPaused() const;
    bool canUndo() const;

    // The microphones present now, for the Settings dialog.
    QList<AudioInputDevice> inputDevices() const;

    // The speech models to choose from, for the Settings dialog.
    const ModelCatalog* modelCatalog() const { return m_catalog; }

    // Why nothing can be typed into other apps at the moment (a permission not
    // granted, say), for the Settings dialog; empty when it can.  Human-readable.
    QString typingProblem() const;

    // Whether downloadModelAgain() can fetch the model in use: not one the user
    // added.
    bool canDownloadModel() const;

    // Find or download the model to use, then load it: the chosen one, or the
    // default while the chosen one is missing (a file of the user's that is
    // gone).  The choice stays as it is in settings().  Call once the UI can
    // show a download (MainWindow defers it until its window is up).
    void start();

    // Use `settings` (normalized first) and save them.  Only what changed is
    // applied: a new model is provisioned and loaded, a new microphone or
    // language is handed on, and the rest takes effect at the next use.  Then
    // settingsApplied() lets the window and the OS integration follow.
    void applySettings(const AppSettings& settings);

    // The texts dictated lately, kept while the settings say so.  In memory
    // only until it is given a file.
    TranscriptHistory* history() const { return m_history; }

    // Whether this is a new user, who has not been through the setup yet; and
    // that they have, which saves the settings.
    bool needsSetup() const { return m_needsSetup; }
    void finishSetup();

    // Where the window was left (none until it is first moved), and saving
    // where it is now.  Kept apart from the settings: saving it never writes
    // a preference.
    WindowState windowState() const;
    void saveWindowState(const WindowState& state);

public slots:
    // Start or stop dictating, with the cue (if enabled) when it happens.
    void setDictating(bool on);
    void toggleDictating() { setDictating(!isDictating()); }
    // Stop or resume typing recognized text, keeping the session running.
    void togglePause();
    // Delete the last text typed, if it can be.
    void undoLastInjection();

    // The global hotkey: press toggles, or with push-to-talk, press starts
    // and release stops.
    void hotkeyPressed();
    void hotkeyReleased();

    // Stop the model download; modelFailed() reports it.
    void cancelModelDownload();
    // Download the chosen model again, even if its file is there (after
    // modelFailed(): a damaged file, one that would not load, or a failed
    // download).  The file is replaced only by a verified download.
    void downloadModelAgain();

signals:
    // A model download began (the file was not on disk); progress follows.
    void modelDownloadStarted();
    // `total` is -1 when the server does not say how large the file is.
    void modelDownloadProgress(qint64 received, qint64 total);
    // The chosen model is not usable: its download failed or was canceled,
    // the file on disk is damaged, or the recognizer could not load it.
    // `error` is human-readable; downloadModelAgain() is the way out if
    // canDownloadModel(), else another model.
    void modelFailed(const QString& error);
    // The model file is in place and the engine is loading it.
    void modelLoading();
    // Dictation just started or stopped and the user wants to hear it.
    void cue();
    // status(), error() or the session's controls (isReady() ... canUndo())
    // may have changed.  Also sent after a request that did nothing (dictating could not
    // start), so whatever showed the request shows what happened instead.
    void stateChanged();
    // A problem to show the user; error() holds it until the status changes.
    // (A model that is not usable is reported through modelFailed() instead.)
    void errorOccurred(const QString& message);
    // Text to preview near the toolbar; empty hides the preview.
    void previewChanged(const QString& text);
    // The microphone's level in [0, 1], for the level meter.
    void inputLevelChanged(qreal level);
    // applySettings() saved and applied settings(); `previous` were in use
    // before.  Sent even when nothing changed, so what must match a setting
    // outside the app (launch at login) can be put right.
    void settingsApplied(const AppSettings& previous);

private:
    // How far the chosen model has come: the one place that is tracked.
    // status() combines it with the session's and with whether a model is
    // loaded (DictationController::isReady()).  Loading stays once the model
    // is in: isReady() says so.
    enum class ModelPhase { NotStarted, Downloading, Loading, Failed };

    // The model to use for the settings now; says so in the log if it is not
    // the chosen one.
    ModelInfo modelToUse() const;
    void setModelPhase(ModelPhase phase);
    // Hold `message` in error() until the status changes.
    void setError(const QString& message);
    // The one place stateChanged() is sent from; drops an error the status has
    // moved on from.
    void notify();
    // Hand `m_settings` to the parts: everything, or what differs from `old`.
    void pushSettings(const AppSettings* old);

    PcmSource*           m_source;
    SttEngine*           m_engine;
    TextSink*            m_sink;
    ModelProvisioner*    m_models;
    const ModelCatalog*  m_catalog;
    QSettings*           m_store;
    DictationController* m_dictation;
    TranscriptHistory*   m_history;
    bool                 m_needsSetup;
    AppSettings          m_settings;
    ModelInfo            m_model;            // in use, or on its way: modelToUse()
    QString              m_speechLanguage;   // as the engine was last told
    ModelPhase           m_modelPhase  = ModelPhase::NotStarted;
    QString              m_error;
    Status               m_errorStatus = Status::Starting;   // status when m_error came
};
