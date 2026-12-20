#pragma once

#include <QObject>
#include <memory>

#include "appcontroller.h"
#include "audiocapture.h"
#include "globalhotkey.h"
#include "modelprovisioner.h"
#include "textinjector.h"
#include "uilanguage.h"
#include "whisperengine.h"

QT_BEGIN_NAMESPACE
class QSettings;
QT_END_NAMESPACE

class MainWindow;

// ─────────────────────────────────────────────────────────────────────────────
//  Application — TrackType put together: the composition root.
//
//  It builds the real parts and hands each to the code that uses it:
//
//      settings file, microphone, recognizer, ─→ AppController ←─ global hotkey
//      text injector, model provisioner              ↑
//                                                MainWindow (toolbar, tray,
//                                                Settings dialog)
//
//  and keeps what lies outside the app in step with the settings: the global
//  hotkey's registration (and telling the user when the OS refuses it),
//  launch at login and the UI language.
//
//  Built into the app, not tracktype_app: it names the concrete whisper,
//  microphone and OS backends, which the tests replace with fakes.
//
//  The members are declared in dependency order, so each part is destroyed
//  before anything it borrows: the window first, the settings file last.
// ─────────────────────────────────────────────────────────────────────────────
class Application : public QObject
{
    Q_OBJECT
public:
    // Needs a QApplication.  Loads the settings and installs the UI language
    // they name, then builds the window without showing it.
    Application();
    ~Application() override;

    // Show the window (unless the user starts in the tray) and, once the event
    // loop runs, find or download the speech model.
    void start();

private:
    // How a refused hotkey is reported: a notification at launch, or a
    // message right after the user picked it in Settings.
    enum class Report { Quietly, Now };
    void registerHotkey(Report report);
    // Bring the OS integration in line with the settings just applied.
    void onSettingsApplied(const AppSettings& previous);

    std::unique_ptr<QSettings> m_store;   // the user's settings file
    UiLanguage       m_language;          // the windows and Settings borrow it
    TextInjector     m_injector;          // types into the focused window
    AudioCapture     m_audio;             // the microphone
    WhisperSttEngine m_engine;            // the recognizer
    ModelProvisioner m_models;            // finds or downloads the model file
    AppController    m_app;               // settings + the dictation session
    GlobalHotkey     m_hotkey;
    std::unique_ptr<MainWindow> m_window;
};
