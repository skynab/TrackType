#pragma once
#include <QWidget>
#include <QPointer>
#include <QSystemTrayIcon>

#include "appsettings.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QProgressDialog;
class QPushButton;
class QSoundEffect;
QT_END_NAMESPACE

class AppController;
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
//  dictation and keeps the settings, and is all of the app the window talks
//  to; Application builds both.
// ─────────────────────────────────────────────────────────────────────────────
class MainWindow : public QWidget
{
    Q_OBJECT
public:
    // `app` and `language` are borrowed and must outlive the window.
    // `language` already shows the UI in the settings' language; Settings
    // previews others with it.
    MainWindow(AppController* app, UiLanguage* language, QWidget* parent = nullptr);

    // Tell the user about a problem outside the dictation session (e.g. the
    // hotkey).  `interrupt`: a message box now, for something they just did;
    // otherwise a tray notification (a message box where there is no tray).
    void showWarning(const QString& text, bool interrupt);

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
    // Everything that follows AppController's state, from it alone: the
    // status dot and its text, the Dictate button, the tray's items.  Runs on
    // every AppController::stateChanged() and language change.
    void showState();
    QString exitButtonToolTip() const;   // depends on "Top X minimizes app"
    void showDownloadDialog();
    void closeDownloadDialog();
    // The chosen model is not usable (AppController::modelFailed): say why and
    // offer to download it again.
    void showModelFailed(const QString& error);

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

    // ── Borrowed from Application ─────────────────────────────
    AppController* m_app;        // settings, the dictation session, the microphone
    UiLanguage*    m_language;   // previewed by the Settings dialog
};
