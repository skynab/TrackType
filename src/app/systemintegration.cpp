#include "systemintegration.h"

#include "appcontroller.h"
#include "logging.h"

#include <QKeySequence>

SystemIntegration::SystemIntegration(AppController* app, Os os, QObject* parent)
    : QObject(parent)
    , m_app(app)
    , m_os(std::move(os))
{
    m_os.setUiLanguage(m_app->settings().language);

    connect(m_app, &AppController::settingsApplied, this, &SystemIntegration::onSettingsApplied);
}

void SystemIntegration::start()
{
    registerHotkey(Report::Quietly);
    if (m_app->settings().launchOnStartup)
        setLaunchOnStartup(true, Report::Quietly);
}

void SystemIntegration::setLaunchOnStartup(bool enable, Report report)
{
    const QString why = m_os.setLaunchOnStartup(enable);
    if (why.isEmpty())
        return;
    qCWarning(lcLogin, "could not turn launching at login %s: %s",
              enable ? "on" : "off", qUtf8Printable(why));
    emit warning((enable ? tr("TrackType could not be set to launch at login.")
                         : tr("TrackType could not be kept from launching at login."))
                     + QLatin1String("\n\n") + why,
                 report == Report::Now);
}

void SystemIntegration::registerHotkey(Report report)
{
    const QKeySequence seq(m_app->settings().hotkey);
    if (m_os.registerHotkey(seq)) {
        qCDebug(lcHotkey, "registered '%s'", qUtf8Printable(seq.toString()));
        return;
    }

    // Only the first chord is registered (and named).
    const QString key = QKeySequence(seq[0]).toString(QKeySequence::NativeText);
    const bool supported = m_os.hotkeySupported(seq);
    qCWarning(lcHotkey, "could not register '%s': %s", qUtf8Printable(seq.toString()),
              supported ? "the OS refused it (in use, or no X display)"
                        : "no native key for it on this platform");
    const QString why = supported
        ? tr("Another application may already be using it.")
        : tr("That key cannot be used as a global hotkey here.");
    emit warning(tr("The dictation hotkey %1 could not be registered. %2\n\n"
                    "Choose another in Settings.").arg(key, why),
                 report == Report::Now);
}

void SystemIntegration::onSettingsApplied(const AppSettings& previous)
{
    const AppSettings& s = m_app->settings();

    // Usually already shown: the Settings dialog previewed it.  Windows
    // retranslate on the LanguageChange this sends, if any.
    m_os.setUiLanguage(s.language);

    // Reconciled unconditionally: the entry must match the setting even when
    // it is unchanged here but was lost externally, never written by an older
    // build, or points at a stale executable path.
    // A message box only for what the user just changed.
    setLaunchOnStartup(s.launchOnStartup, s.launchOnStartup != previous.launchOnStartup
                                              ? Report::Now : Report::Quietly);

    // Push-to-talk is read at each press; only the key needs registering.
    if (s.hotkey != previous.hotkey)
        registerHotkey(Report::Now);
}
