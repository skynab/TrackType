#include "application.h"

#include "launchonstartup.h"
#include "logging.h"
#include "mainwindow.h"
#include "modelmanager.h"

#include <QApplication>
#include <QKeySequence>
#include <QSettings>
#include <QTimer>

Application::Application()
    : m_store(AppSettings::openStore())
    , m_language(qApp)
    , m_models(ModelManager::modelsDir())
    , m_app(&m_audio, &m_engine, &m_injector, &m_models, m_store.get())
{
    // The saved UI language, before any text is shown.  It outlives the
    // window, which previews others from Settings.
    m_language.setLanguage(m_app.settings().language);

    connect(&m_hotkey, &GlobalHotkey::pressed,  &m_app, &AppController::hotkeyPressed);
    connect(&m_hotkey, &GlobalHotkey::released, &m_app, &AppController::hotkeyReleased);

    // Only re-asserted when enabled, so the OS registration of a user who
    // opted out is never touched at launch.  Enabling rewrites the entry, which
    // repairs one that was removed or points at an old executable.
    if (m_app.settings().launchOnStartup)
        LaunchOnStartup::set(true);

    connect(&m_app, &AppController::settingsApplied, this, &Application::onSettingsApplied);

    m_window = std::make_unique<MainWindow>(&m_app, &m_language);
}

Application::~Application() = default;

void Application::start()
{
    // "Start minimized to tray": the window is never shown, rather than
    // flashing on screen and then hiding.
    if (!m_app.settings().startMinimized)
        m_window->show();

    // Once the window and its tray icon exist, so a refusal can be shown.
    registerHotkey(Report::Quietly);

    // Once the event loop is running, so the window is up before any download
    // dialog appears.
    QTimer::singleShot(0, &m_app, &AppController::start);
}

void Application::registerHotkey(Report report)
{
    const QKeySequence seq(m_app.settings().hotkey);
    if (m_hotkey.setShortcut(seq)) {
        qCDebug(lcHotkey, "registered '%s'", qUtf8Printable(seq.toString()));
        return;
    }

    // Only the first chord is registered (and named).
    const QString key = QKeySequence(seq[0]).toString(QKeySequence::NativeText);
    const bool supported = GlobalHotkey::supportsKey(seq);
    qCWarning(lcHotkey, "could not register '%s': %s", qUtf8Printable(seq.toString()),
              supported ? "the OS refused it (in use, or no X display)"
                        : "no native key for it on this platform");
    const QString why = supported
        ? tr("Another application may already be using it.")
        : tr("That key cannot be used as a global hotkey here.");
    m_window->showWarning(
        tr("The dictation hotkey %1 could not be registered. %2\n\n"
           "Choose another in Settings.").arg(key, why),
        report == Report::Now);
}

void Application::onSettingsApplied(const AppSettings& previous)
{
    const AppSettings& s = m_app.settings();

    // Usually already shown: the Settings dialog previewed it.  Windows
    // retranslate on the LanguageChange this sends, if any.
    m_language.setLanguage(s.language);

    // Reconciled unconditionally: the entry must match the setting even when
    // it is unchanged here but was lost externally, never written by an older
    // build, or points at a stale executable path.
    LaunchOnStartup::set(s.launchOnStartup);

    // Push-to-talk is read at each press; only the key needs registering.
    if (s.hotkey != previous.hotkey)
        registerHotkey(Report::Now);
}
