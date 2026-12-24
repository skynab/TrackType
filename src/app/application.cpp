#include "application.h"

#include "launchonstartup.h"
#include "mainwindow.h"
#include "transcripthistory.h"
#include "whisperdecoder.h"

#include <QApplication>
#include <QKeySequence>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

Application::Application()
    : m_store(AppSettings::openStore())
    , m_language(qApp)
    , m_injector(KeyboardOutput::system())
    , m_catalog(ModelCatalog::defaultModelsDir(),
                ModelCatalog::builtIn(WhisperDecoder::hasFastGpu()))
    , m_models(m_catalog.modelsDir())
    , m_app(&m_audio, &m_engine, &m_injector, &m_models, &m_catalog, m_store.get())
    // Sets the saved UI language before the window shows any text; the
    // language outlives the window, which previews others from Settings.
    , m_system(&m_app, {
          [this](const QKeySequence& seq){ return m_hotkey.setShortcut(seq); },
          [](const QKeySequence& seq){ return GlobalHotkey::supportsKey(seq); },
          [](bool enable){ return LaunchOnStartup::set(enable); },
          [this](const QString& language){ m_language.setLanguage(language); },
      })
    , m_updates(QCoreApplication::applicationVersion())
{
    m_app.history()->setFile(
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
        + QStringLiteral("/history.json"));

    connect(&m_hotkey, &GlobalHotkey::pressed,  &m_app, &AppController::hotkeyPressed);
    connect(&m_hotkey, &GlobalHotkey::released, &m_app, &AppController::hotkeyReleased);

    m_cue.setSource(QUrl(QStringLiteral("qrc:/sounds/click-noise.wav")));
    connect(&m_app, &AppController::cue, &m_cue, &QSoundEffect::play);

    m_window = std::make_unique<MainWindow>(&m_app, &m_language);
    connect(&m_system, &SystemIntegration::warning, m_window.get(), &MainWindow::showWarning);

    connect(&m_app, &AppController::settingsApplied, this, &Application::followUpdateSetting);
    connect(&m_updates, &UpdateChecker::updateAvailable, this,
            [this](const QString& version, const QUrl& page){
        // The menu has it from now on; a notification once per version.
        const QString key = QStringLiteral("update/notified");
        const bool notify = m_store->value(key).toString() != version;
        m_store->setValue(key, version);
        m_window->showUpdate(version, page, notify);
    });
}

// Not before a new user has seen, in the setup, that it can be turned off.
void Application::followUpdateSetting()
{
    m_updates.setEnabled(m_app.settings().checkForUpdates && !m_app.needsSetup());
}

Application::~Application() = default;

void Application::start()
{
    // "Start minimized to tray": the window is never shown, rather than
    // flashing on screen and then hiding.
    if (!m_app.settings().startMinimized)
        m_window->show();

    // Once the window and its tray icon exist, so a refusal can be shown.
    m_system.start();
    followUpdateSetting();
    if (m_app.needsSetup())
        m_window->showSetup();

    // Once the event loop is running, so the window is up before any download
    // dialog appears.
    QTimer::singleShot(0, &m_app, &AppController::start);
}
