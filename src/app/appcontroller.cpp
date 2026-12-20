#include "appcontroller.h"

#include "modelmanager.h"
#include "modelprovisioner.h"
#include "pcmsource.h"
#include "sttengine.h"
#include "textsink.h"

#include <QSettings>

AppController::AppController(PcmSource* source, SttEngine* engine, TextSink* sink,
                             ModelProvisioner* models, QSettings* store,
                             QObject* parent)
    : QObject(parent)
    , m_source(source)
    , m_engine(engine)
    , m_sink(sink)
    , m_models(models)
    , m_store(store)
    , m_dictation(new DictationController(source, engine, sink, this))
    , m_settings(AppSettings::load(*store).normalized())
{
    connect(m_models, &ModelProvisioner::downloadStarted,
            this, &AppController::modelDownloadStarted);
    connect(m_models, &ModelProvisioner::progress,
            this, &AppController::modelDownloadProgress);
    connect(m_models, &ModelProvisioner::ready, this, [this](const QString& path){
        emit modelLoading();
        m_dictation->loadModel(path);
    });
    connect(m_models, &ModelProvisioner::failed, this, [this](const QString& error){
        m_downloadFailed = true;
        emit modelDownloadFailed(error);
    });

    pushSettings(nullptr);
}

bool AppController::modelMissing() const
{
    return m_downloadFailed
        || m_dictation->status() == DictationController::Status::NoModel;
}

void AppController::start()
{
    provisionModel();
}

// A download still running for a previous choice is dropped (only the latest
// request is answered).
void AppController::provisionModel()
{
    m_downloadFailed = false;
    m_models->provision(ModelManager::modelInfo(m_settings.sttModel));
}

void AppController::applySettings(const AppSettings& settings)
{
    const AppSettings old = m_settings;
    m_settings = settings.normalized();
    m_settings.save(*m_store);
    pushSettings(&old);
    emit settingsApplied(old);
}

WindowState AppController::windowState() const
{
    return WindowState::load(*m_store);
}

void AppController::saveWindowState(const WindowState& state)
{
    state.save(*m_store);
}

void AppController::pushSettings(const AppSettings* old)
{
    const AppSettings& s = m_settings;

    // The microphone and the recognizer's language restart or reconfigure
    // something, so they are handed on only when they change.
    if (!old || s.inputDevice != old->inputDevice)
        m_source->setInputDevice(s.inputDevice);
    if (!old || s.sttLanguage != old->sttLanguage)
        m_engine->setLanguage(s.sttLanguage);

    // Plain values, read at the next use.
    m_sink->setInjectionMode(s.injectionMode);
    m_dictation->setInjectPartials(s.injectPartials);
    m_dictation->setAutoFormat(s.autoFormat);
    m_dictation->setCommands(s.commands);

    // At first the model waits for start(); later a different one is fetched
    // and loaded now.
    if (old && s.sttModel != old->sttModel)
        provisionModel();
}

void AppController::setDictating(bool on)
{
    if (on == m_dictation->isDictating())
        return;
    if (on)
        m_dictation->start();
    else
        m_dictation->stop();
    // Not when it did not happen (the microphone failed to open).
    if (m_dictation->isDictating() == on && m_settings.audioFeedback)
        emit cue();
}

void AppController::hotkeyPressed()
{
    if (!m_dictation->isReady())
        return;
    if (m_settings.hotkeyPushToTalk)
        setDictating(true);   // start while held
    else
        toggleDictating();    // press toggles
}

void AppController::hotkeyReleased()
{
    // Only push-to-talk reacts to release.  (On Windows the release comes
    // right after the press, so push-to-talk there behaves like toggle.)
    if (m_settings.hotkeyPushToTalk)
        setDictating(false);
}

void AppController::cancelModelDownload()
{
    m_models->cancel();
}
