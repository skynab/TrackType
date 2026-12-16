#pragma once

#include <QObject>
#include <QString>

#include "appsettings.h"
#include "dictationcontroller.h"

class ModelProvisioner;
class PcmSource;
class SttEngine;
class TextSink;

// ─────────────────────────────────────────────────────────────────────────────
//  AppController — the app without its windows: the user's settings, applied
//  to the dictation pipeline, and what the controls (Dictate button, tray,
//  hotkey) do.
//
//      settings ─┬─→ PcmSource (microphone)       ─┐
//                ├─→ SttEngine (recognizer)        ├─ DictationController
//                ├─→ TextSink  (focused window)   ─┘
//                └─→ ModelProvisioner → the model the engine loads
//
//  It owns the settings in use (always normalized()), the session
//  (DictationController) and the rules around it: which model to provision
//  and load, what a hotkey press does, when the start/stop cue sounds.
//
//  No widgets and no user-visible text: MainWindow shows the state, the
//  download dialog and the messages.  The source, engine, sink and provisioner
//  are borrowed and must outlive the controller; tests pass fakes.
// ─────────────────────────────────────────────────────────────────────────────
class AppController : public QObject
{
    Q_OBJECT
public:
    AppController(PcmSource* source, SttEngine* engine, TextSink* sink,
                  ModelProvisioner* models, const AppSettings& settings,
                  QObject* parent = nullptr);

    // The settings in use (normalized).
    const AppSettings& settings() const { return m_settings; }

    // The session, for its state and signals (status, errors, preview, undo).
    DictationController* dictation() const { return m_dictation; }

    // No model is loaded or on its way: the last download or load failed.
    bool modelMissing() const;

    // Find or download the chosen model, then load it.  Call once the UI can
    // show a download (MainWindow defers it until its window is up).
    void start();

    // Use `settings` (normalized first).  Only what changed is applied: a new
    // model is provisioned and loaded, a new microphone or language is handed
    // on, and the rest takes effect at the next use.
    void applySettings(const AppSettings& settings);

public slots:
    // Start or stop dictating, with the cue (if enabled) when it happens.
    void setDictating(bool on);
    void toggleDictating() { setDictating(!m_dictation->isDictating()); }

    // The global hotkey: press toggles, or with push-to-talk, press starts
    // and release stops.
    void hotkeyPressed();
    void hotkeyReleased();

    // Stop the model download; modelDownloadFailed() reports it.
    void cancelModelDownload();

signals:
    // A model download began (the file was not on disk); progress follows.
    void modelDownloadStarted();
    // `total` is -1 when the server does not say how large the file is.
    void modelDownloadProgress(qint64 received, qint64 total);
    // The download failed or was canceled; `error` is human-readable.
    void modelDownloadFailed(const QString& error);
    // The model file is in place and the engine is loading it.
    void modelLoading();
    // Dictation just started or stopped and the user wants to hear it.
    void cue();

private:
    void provisionModel();
    // Hand `m_settings` to the parts: everything, or what differs from `old`.
    void pushSettings(const AppSettings* old);

    PcmSource*           m_source;
    SttEngine*           m_engine;
    TextSink*            m_sink;
    ModelProvisioner*    m_models;
    DictationController* m_dictation;
    AppSettings          m_settings;
    bool                 m_downloadFailed = false;
};
