#pragma once

#include <QObject>
#include <QString>
#include <functional>

QT_BEGIN_NAMESPACE
class QKeySequence;
QT_END_NAMESPACE

class AppController;
struct AppSettings;

// ─────────────────────────────────────────────────────────────────────────────
//  SystemIntegration — keeps what lies outside the app in step with the
//  settings: the global hotkey's registration (and telling the user when the
//  OS refuses it), launch at login and the UI language.
//
//  It follows AppController's settings: at once when built, the hotkey at
//  start(), and again each time settings are applied.  The OS calls are
//  handed in (Os), so Application passes the real ones (GlobalHotkey,
//  LaunchOnStartup, UiLanguage) and tests pass recorders.  What to tell the
//  user comes out as warning(); the window shows it.
// ─────────────────────────────────────────────────────────────────────────────
class SystemIntegration : public QObject
{
    Q_OBJECT
public:
    struct Os
    {
        // Register `seq` as the global hotkey (an empty one clears it); false
        // if the OS refused it or it has no native key.
        std::function<bool(const QKeySequence& seq)> registerHotkey;
        // Whether `seq`'s key can be a global hotkey here at all.
        std::function<bool(const QKeySequence& seq)> hotkeySupported;
        // Register the app to start at login, or remove the registration.
        std::function<void(bool enable)> setLaunchOnStartup;
        // Show the UI in `language` (a settings code).
        std::function<void(const QString& language)> setUiLanguage;
    };

    // `app` is borrowed and must outlive this.  Sets the UI language from its
    // settings at once (before any text is shown), and re-asserts launch at
    // login if it is enabled: rewriting the entry repairs one that was removed
    // or points at an old executable.  An opted-out user's OS registration is
    // never touched at launch.
    SystemIntegration(AppController* app, Os os, QObject* parent = nullptr);

    // Register the saved hotkey.  A refusal is reported quietly (a tray
    // notification), so call this once the window and its tray icon exist.
    void start();

signals:
    // Something to tell the user.  `interrupt`: a message box now, for
    // something they just did; otherwise a notification.
    void warning(const QString& text, bool interrupt);

private:
    enum class Report { Quietly, Now };
    void registerHotkey(Report report);
    void onSettingsApplied(const AppSettings& previous);

    AppController* m_app;
    Os             m_os;
};
