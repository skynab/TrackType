#pragma once
#include <QWidget>
#include <QPointer>
#include <QSystemTrayIcon>
#include <functional>
#include <memory>

#include "appsettings.h"
#include "dictationcontroller.h"
#include "textinjector.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QProgressDialog;
class QPushButton;
class QSettings;
class QSoundEffect;
QT_END_NAMESPACE

class AppController;
class AudioCapture;
class EdgeDock;
class GlobalHotkey;
class LevelMeter;
class TranscriptPreview;
class TrayMenu;
class UiLanguage;

// ─────────────────────────────────────────────────────────────────────────────
//  MainWindow — the floating toolbar, and the app's composition root.
//
//  It builds the pipeline parts (microphone, recognizer, text injector, model
//  provisioner) and hands them to AppController, which applies the settings
//  and runs dictation.  What stays here is what the user sees: the toolbar
//  and its status dot, the tray (TrayMenu), the download dialog and messages,
//  the window's own settings (opacity, always on top, edge dock, language),
//  the global hotkey's registration, and saving settings.
// ─────────────────────────────────────────────────────────────────────────────
class MainWindow : public QWidget
{
    Q_OBJECT
public:
    // `settings` are the persisted preferences, and `language` shows the UI
    // in settings.language already (main() sets it before any window exists).
    explicit MainWindow(const AppSettings& settings, UiLanguage* language,
                        QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void paintEvent(QPaintEvent*)  override;
    void closeEvent(QCloseEvent*)  override;
    void changeEvent(QEvent*)      override;
    void showEvent(QShowEvent*)    override;

private:
    const AppSettings& settings() const;

    void initPipeline(const AppSettings& settings);
    void connectApp();
    void connectTray();
    void applyWindowFlags();     // frameless / always-on-top (+ macOS behaviour)
    void buildUi();
    // Dictate button (checked/enabled/tooltip) and the tray's Start/Stop and
    // Pause/Resume, from the controller's state.
    void updateDictationUi();
    QString exitButtonToolTip() const;   // depends on "Top X minimizes app"
    void showDownloadDialog();
    void closeDownloadDialog();

    // The user asked to start or stop (button or tray); the controls then show
    // what actually happened.
    void requestDictating(bool on);

    // STT status surfaced in the toolbar (a coloured dot + tooltip) and tray.
    // `text` is asked again when the UI language changes, so a status shown
    // with tr() follows the language; an error message is shown as it came.
    enum class SttState { Idle, Busy, Listening, Transcribing, Injecting, Paused, Error };
    using StatusText = std::function<QString()>;
    void setSttStatus(SttState state, StatusText text);
    void showStatus();   // the current status, in the current language
    void onDictationStatus(DictationController::Status status);

    void onSettingsClicked();
    void onExitClicked();
    void toggleVisible();
    // Save `requested` and apply it: the pipeline through AppController, the
    // window's own settings here, each only if it changed.
    void applySettings(const AppSettings& requested);

    void registerHotkey();       // (re)register the global dictation hotkey
    void saveWindowPosition();
    void restoreWindowPosition();
    void retranslateUi();
    // Re-assert the launch-on-startup registration at launch so it self-heals if
    // the entry was removed externally or the executable path changed.
    void syncLaunchOnStartup();

    // ── UI elements ───────────────────────────────────────────
    QWidget*      m_titleBar   = nullptr;
    QLabel*       m_titleIcon  = nullptr;
    QLabel*       m_titleLabel = nullptr;
    QPushButton*  m_dictateBtn = nullptr;   // primary "Dictate" toggle
    QPushButton*  m_settingsBtn= nullptr;
    QPushButton*  m_exitBtn    = nullptr;
    LevelMeter*   m_levelMeter = nullptr;
    QLabel*       m_statusDot  = nullptr;
    TrayMenu*     m_tray       = nullptr;
    EdgeDock*     m_edgeDock   = nullptr;   // edge lock / slide-hide
    TranscriptPreview*        m_preview = nullptr;
    QPointer<QProgressDialog> m_downloadDialog;
    QSoundEffect* m_clickSound = nullptr;
    UiLanguage*   m_language   = nullptr;   // borrowed from main()
    SttState      m_sttState   = SttState::Busy;
    StatusText    m_statusText;

    // ── The app ───────────────────────────────────────────────
    // AppController borrows the pipeline parts; ~MainWindow deletes it first.
    AudioCapture*  m_audio    = nullptr;    // the microphone (for the level meter)
    TextInjector   m_injector;              // types into the focused window
    AppController* m_app      = nullptr;    // settings + the dictation session
    GlobalHotkey*  m_hotkey   = nullptr;
    std::unique_ptr<QSettings> m_store;     // saves the settings and WindowState
};
