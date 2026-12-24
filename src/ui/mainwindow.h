#pragma once
#include <QPointer>
#include <QUrl>
#include <QWidget>
#include <QSystemTrayIcon>

#include "appsettings.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QPushButton;
QT_END_NAMESPACE

class AppController;
class EdgeDock;
class HistoryDialog;
class LevelMeter;
class ModelDialogs;
class SettingsDialog;
class TranscriptPreview;
class TrayMenu;
class UiLanguage;

// ─────────────────────────────────────────────────────────────────────────────
//  MainWindow — the floating toolbar: what the user sees of AppController.
//
//  The toolbar and its status dot, the tray (TrayMenu), the model's download
//  and failure dialogs (ModelDialogs), messages, the Settings dialog, and the
//  window's own settings (opacity, always on top, edge dock, where it was
//  left).  AppController runs dictation and keeps the settings, and is all of
//  the app the window talks to; Application builds both.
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

    // A newer `version` is to be had at `page`: the tray menu offers it, and
    // with `notify` the user is told so now.
    void showUpdate(const QString& version, const QUrl& page, bool notify);

    // Take a new user through the setup (SetupDialog).
    void showSetup();

protected:
    void paintEvent(QPaintEvent*)  override;
    void closeEvent(QCloseEvent*)  override;
    void changeEvent(QEvent*)      override;
    void showEvent(QShowEvent*)    override;
    bool eventFilter(QObject* watched, QEvent*) override;   // on the app: is it quitting?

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

    void onSettingsClicked();   // one dialog at a time
    void showHistory();         // likewise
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
    TranscriptPreview* m_preview = nullptr;
    ModelDialogs* m_modelDialogs = nullptr;
    QPointer<SettingsDialog> m_settingsDialog;   // while it is open

    QPointer<HistoryDialog>  m_historyDialog;    // likewise
    QUrl m_updatePage;

    bool m_quitting = false;   // the app is closing its windows to quit

    // ── Borrowed from Application ─────────────────────────────
    AppController* m_app;        // settings, the dictation session, the microphone
    UiLanguage*    m_language;   // previewed by the Settings dialog
};
