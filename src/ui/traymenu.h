#pragma once

#include <QObject>
#include <QString>
#include <QSystemTrayIcon>
#include <memory>

QT_BEGIN_NAMESPACE
class QAction;
class QMenu;
QT_END_NAMESPACE

// ─────────────────────────────────────────────────────────────────────────────
//  TrayMenu — the system tray icon and its menu: Show / Hide, Start/Stop
//  Dictation, Pause/Resume Injecting, Undo Last Injection, the history and a
//  newer version when there are such, Settings, Quit.
//
//  It only shows state and reports clicks; MainWindow decides what they do.
//  Where the desktop has no system tray, nothing is created and every call is
//  a no-op, so callers need no checks.
// ─────────────────────────────────────────────────────────────────────────────
class TrayMenu : public QObject
{
    Q_OBJECT
public:
    explicit TrayMenu(QObject* parent = nullptr);
    ~TrayMenu() override;

    bool isAvailable() const { return m_tray != nullptr; }

    // The dictation items, from the session's state.
    void setDictationState(bool ready, bool dictating, bool paused, bool canUndo);

    // The current status, shown in the icon's tooltip.
    void setStatus(const QString& text);

    // A balloon / notification from the tray icon.
    void showMessage(const QString& title, const QString& text,
                     QSystemTrayIcon::MessageIcon icon, int msecs);

    // Offer the history of dictated texts, or not (as at first).
    void setHistoryAvailable(bool available);
    // Offer the newer `version`.
    void setUpdate(const QString& version);

    void retranslateUi();

signals:
    void showHideRequested();
    void dictateRequested();       // Start/Stop Dictation
    void pauseRequested();         // Pause/Resume Injecting
    void undoRequested();
    void historyRequested();
    void updateRequested();
    void settingsRequested();
    void quitRequested();
    // The icon itself was clicked or double-clicked.
    void iconActivated();

private:
    void updateTexts();

    QSystemTrayIcon*       m_tray = nullptr;
    std::unique_ptr<QMenu> m_menu;
    QAction* m_showAct     = nullptr;
    QAction* m_dictateAct  = nullptr;
    QAction* m_pauseAct    = nullptr;
    QAction* m_undoAct     = nullptr;
    QAction* m_historyAct  = nullptr;
    QAction* m_updateAct   = nullptr;
    QAction* m_settingsAct = nullptr;
    QAction* m_quitAct     = nullptr;

    bool    m_dictating = false;
    bool    m_paused    = false;
    QString m_update;   // the newer version, if there is one
    QString m_status;   // empty until the first setStatus()
};
