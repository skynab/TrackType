#pragma once
#include <QWidget>
#include <QPointer>
#include <QSystemTrayIcon>
#include <functional>

#include "appsettings.h"
#include "dictationcontroller.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QProgressDialog;
class QPushButton;
class QSoundEffect;
QT_END_NAMESPACE

class AppController;
class AudioCapture;
class EdgeDock;
class LevelMeter;
class TranscriptPreview;
class TrayMenu;
class UiLanguage;

// ─────────────────────────────────────────────────────────────────────────────
//  MainWindow — the floating toolbar: what the user sees of AppController.
//
//  The toolbar and its status dot, the tray (TrayMenu), the download dialog
//  and messages, the Settings dialog, and the window's own settings (opacity,
//  always on top, edge dock, where it was left).  AppController runs
//  dictation and keeps the settings; Application builds both.
// ─────────────────────────────────────────────────────────────────────────────
class MainWindow : public QWidget
{
    Q_OBJECT
public:
    // `app`, `audio` (for the level meter) and `language` are borrowed and
    // must outlive the window.  `language` already shows the UI in the
    // settings' language; Settings previews others with it.
    MainWindow(AppController* app, AudioCapture* audio, UiLanguage* language,
               QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent*)  override;
    void closeEvent(QCloseEvent*)  override;
    void changeEvent(QEvent*)      override;
    void showEvent(QShowEvent*)    override;

private:
    const AppSettings& settings() const;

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
    // AppController applied new settings: follow the window's own, each only
    // if it changed.
    void onSettingsApplied(const AppSettings& previous);

    void saveWindowPosition();
    void restoreWindowPosition();
    void retranslateUi();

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
    SttState      m_sttState   = SttState::Busy;
    StatusText    m_statusText;

    // ── Borrowed from Application ─────────────────────────────
    AppController* m_app;        // settings + the dictation session
    AudioCapture*  m_audio;      // the microphone (for the level meter)
    UiLanguage*    m_language;   // previewed by the Settings dialog
};
