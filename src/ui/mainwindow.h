#pragma once
#include <QWidget>
#include <QPushButton>
#include <QLabel>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QTimer>
#include <QAction>
#include <QSettings>
#include <QSoundEffect>
#include <QTranslator>
#include <QPointer>
#include <QProgressDialog>
#include "appsettings.h"
#include "dictationcontroller.h"
#include "textinjector.h"

class AudioCapture;
class LevelMeter;
class WhisperSttEngine;
class GlobalHotkey;
class TranscriptPreview;
class EdgeDock;
class ModelProvisioner;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    // `settings` are the persisted preferences (main() has already loaded them
    // to install the startup translator).
    explicit MainWindow(const AppSettings& settings,
                        QTranslator* startupTranslator = nullptr,
                        QWidget* parent = nullptr);
    ~MainWindow() override = default;

protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*)  override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void paintEvent(QPaintEvent*)      override;
    void closeEvent(QCloseEvent*)      override;
    void changeEvent(QEvent*)          override;
    void showEvent(QShowEvent*)        override;

private slots:
    void onSettingsClicked();
    void onExitClicked();
    void onTrayActivated(QSystemTrayIcon::ActivationReason);
    void applySettings(const AppSettings& s);

private:
    void applyWindowFlags();     // frameless / always-on-top (+ macOS behaviour)
    void buildUi();
    void buildTray();
    // Dictate button (checked/enabled/tooltip) and the tray's Start/Stop and
    // Pause/Resume, from the controller's state.
    void updateDictationUi();
    QString exitButtonToolTip() const;   // depends on "Top X minimizes app"
    void initAudio();
    void initStt();
    void initModels();
    void ensureModelThenStart();
    void showDownloadDialog();
    void closeDownloadDialog();
    void applyInjectionSettings();

    // Start or stop dictating (button, tray, hotkey), with the audio cue.
    void setDictating(bool on);

    // STT status surfaced in the toolbar (a coloured dot + tooltip) and tray.
    enum class SttState { Idle, Busy, Listening, Transcribing, Injecting, Paused, Error };
    void setSttStatus(SttState state, const QString& text);
    void onDictationStatus(DictationController::Status status);

    void setupHotkey();          // (re)register the global dictation hotkey
    void onHotkeyPressed();
    void onHotkeyReleased();
    void playCue();              // optional start/stop audio cue
    void saveWindowPosition();
    void restoreWindowPosition();
    void retranslateUi();
    void installLanguage(const QString& lang);
    // Re-assert the launch-on-startup registration at launch so it self-heals if
    // the entry was removed externally or the executable path changed.
    void syncLaunchOnStartup();

    // ── Resize helpers ────────────────────────────────────────────
    enum class ResizeEdge {
        None,
        Left, Right, Top, Bottom,
        TopLeft, TopRight, BottomLeft, BottomRight
    };
    ResizeEdge edgeAt(QPoint pos) const;
    static Qt::CursorShape cursorForEdge(ResizeEdge e);
    static constexpr int RESIZE_MARGIN = 10;

    // ── UI elements ───────────────────────────────────────────
    QWidget*      m_titleBar   = nullptr;
    QLabel*       m_titleIcon  = nullptr;
    QLabel*       m_titleLabel = nullptr;
    QPushButton*  m_dictateBtn = nullptr;   // primary "Dictate" toggle
    QPushButton*  m_settingsBtn= nullptr;
    QPushButton*  m_exitBtn    = nullptr;
    LevelMeter*   m_levelMeter = nullptr;
    QLabel*       m_statusDot  = nullptr;

    // ── State ─────────────────────────────────────────────────
    bool        m_dragging     = false;  // window drag in progress
    QPoint      m_dragOffset;            // for window dragging
    ResizeEdge  m_resizeEdge  = ResizeEdge::None;
    QPoint      m_resizeStart;           // global pos when resize began
    QRect       m_resizeGeo;             // window geometry when resize began

    EdgeDock*   m_edgeDock    = nullptr;  // edge lock / slide-hide

    // ── Sub-objects ───────────────────────────────────────────
    AudioCapture*     m_audio      = nullptr;
    WhisperSttEngine* m_stt        = nullptr;
    TextInjector      m_injector;            // types into the focused window
    DictationController* m_dictation = nullptr;  // the session: audio → STT → text
    ModelProvisioner* m_models     = nullptr;  // finds or downloads the model file
    QPointer<QProgressDialog> m_downloadDialog;
    bool              m_modelDownloadFailed = false;   // the last download failed
    GlobalHotkey*     m_hotkey     = nullptr;
    TranscriptPreview* m_preview   = nullptr;
    QSystemTrayIcon*  m_tray       = nullptr;
    QMenu*            m_trayMenu   = nullptr;
    QAction*          m_showAct    = nullptr;
    QAction*          m_dictateAct = nullptr;
    QAction*          m_pauseAct   = nullptr;
    QAction*          m_undoAct    = nullptr;
    QAction*          m_settingsAct= nullptr;
    QAction*          m_quitAct    = nullptr;
    QTranslator*      m_translator = nullptr;
    QSoundEffect*     m_clickSound = nullptr;

    AppSettings   m_settings;
    std::unique_ptr<QSettings> m_store = AppSettings::openStore();   // saves m_settings and WindowState
};
