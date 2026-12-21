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
//  settings: the global hotkey's registration, launch at login (telling the
//  user when the OS refuses either) and the UI language.
//
//  It follows AppController's settings: the language at once when built, the
//  rest at start(), and all again each time settings are applied.  The OS calls are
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
        // Returns an empty string, or why it could not (for the user).
        std::function<QString(bool enable)> setLaunchOnStartup;
        // Show the UI in `language` (a settings code).
        std::function<void(const QString& language)> setUiLanguage;
    };

    // `app` is borrowed and must outlive this.  Sets the UI language from its
    // settings at once (before any text is shown).
    SystemIntegration(AppController* app, Os os, QObject* parent = nullptr);

    // Register the saved hotkey, and re-assert launch at login if it is
    // enabled: that repairs an entry that was removed or points at an old
    // executable.  An opted-out user's OS registration is not touched.  A
    // refusal is reported quietly (a tray notification), so call this once the
    // window and its tray icon exist.
    void start();

signals:
    // Something to tell the user.  `interrupt`: a message box now, for
    // something they just did; otherwise a notification.
    void warning(const QString& text, bool interrupt);

private:
    enum class Report { Quietly, Now };
    void registerHotkey(Report report);
    void setLaunchOnStartup(bool enable, Report report);
    void onSettingsApplied(const AppSettings& previous);

    AppController* m_app;
    Os             m_os;
};
