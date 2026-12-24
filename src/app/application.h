#pragma once

#include <QObject>
#include <QSoundEffect>
#include <memory>

#include "appcontroller.h"
#include "audiocapture.h"
#include "globalhotkey.h"
#include "modelcatalog.h"
#include "modelprovisioner.h"
#include "systemintegration.h"
#include "textinjector.h"
#include "updatechecker.h"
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
//  and hands SystemIntegration the OS calls that keep what lies outside the
//  app in step with the settings: the global hotkey, launch at login and the
//  UI language.  It also plays the start/stop cue (AppController::cue()).
//
//  Built into the app, not tracktype_app: it names the concrete whisper,
//  microphone, sound and OS backends, which the tests replace with fakes.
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
    void followUpdateSetting();

    std::unique_ptr<QSettings> m_store;   // the user's settings file
    UiLanguage       m_language;          // the windows and Settings borrow it
    TextInjector     m_injector;          // types into the focused window
    AudioCapture     m_audio;             // the microphone
    WhisperSttEngine m_engine;            // the recognizer
    ModelCatalog     m_catalog;           // the models on offer, and their folder
    ModelProvisioner m_models;            // finds or downloads the model file
    AppController    m_app;               // settings + the dictation session
    GlobalHotkey     m_hotkey;
    SystemIntegration m_system;           // the hotkey, launch at login, UI language
    QSoundEffect     m_cue;               // dictation started or stopped
    UpdateChecker    m_updates;           // tells of a newer version
    std::unique_ptr<MainWindow> m_window;
};
