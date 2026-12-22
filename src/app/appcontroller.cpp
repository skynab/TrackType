#include "appcontroller.h"

#include "dictationcontroller.h"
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
    connect(m_models, &ModelProvisioner::downloadStarted, this, [this]{
        setModelPhase(ModelPhase::Downloading);
        emit modelDownloadStarted();
    });
    connect(m_models, &ModelProvisioner::progress,
            this, &AppController::modelDownloadProgress);
    connect(m_models, &ModelProvisioner::ready, this, [this](const QString& path){
        m_modelPhase = ModelPhase::Loading;
        emit modelLoading();
        m_dictation->loadModel(path);   // stops a session and unloads the old model first
        notify();
    });
    connect(m_models, &ModelProvisioner::failed, this, [this](const QString& error){
        setModelPhase(ModelPhase::Failed);
        emit modelFailed(error);
    });

    connect(m_dictation, &DictationController::statusChanged, this, &AppController::notify);
    connect(m_dictation, &DictationController::readyChanged,  this, &AppController::notify);
    connect(m_dictation, &DictationController::undoAvailableChanged,
            this, &AppController::notify);
    connect(m_dictation, &DictationController::errorOccurred, this, [this](const QString& msg){
        setError(msg);
        emit errorOccurred(msg);
    });
    connect(m_dictation, &DictationController::modelLoadFailed, this, [this](const QString& msg){
        m_modelPhase = ModelPhase::Failed;
        setError(msg);   // the status dot shows why there is no model
        emit modelFailed(msg);
    });
    connect(m_dictation, &DictationController::previewChanged,
            this, &AppController::previewChanged);
    connect(m_source, &PcmSource::levelChanged, this, &AppController::inputLevelChanged);

    pushSettings(nullptr);
}

AppController::Status AppController::status() const
{
    // A session in progress shows as itself.
    using D = DictationController::Status;
    switch (m_dictation->status()) {
    case D::Listening:    return Status::Listening;
    case D::Transcribing: return Status::Transcribing;
    case D::Injecting:    return Status::Injecting;
    case D::Paused:       return Status::Paused;
    case D::Idle:         break;
    }
    // Then a download, even over a loaded model (which still dictates).
    if (m_modelPhase == ModelPhase::Downloading)
        return Status::Downloading;
    // A loaded model is ready, even if a newer choice failed to arrive.
    if (m_dictation->isReady())
        return Status::Ready;
    // Otherwise how far the chosen model has come.
    switch (m_modelPhase) {
    case ModelPhase::NotStarted:  return Status::Starting;
    case ModelPhase::Downloading: return Status::Downloading;
    case ModelPhase::Loading:     return Status::Loading;
    case ModelPhase::Failed:      return Status::NoModel;
    }
    return Status::Starting;
}

bool AppController::isReady() const     { return m_dictation->isReady(); }
bool AppController::isDictating() const { return m_dictation->isDictating(); }
bool AppController::isPaused() const    { return m_dictation->isPaused(); }
bool AppController::canUndo() const     { return m_dictation->canUndo(); }

QList<AudioInputDevice> AppController::inputDevices() const
{
    return m_source->inputDevices();
}

QString AppController::typingProblem() const
{
    return m_sink->typingProblem();
}

void AppController::setModelPhase(ModelPhase phase)
{
    m_modelPhase = phase;
    notify();
}

void AppController::setError(const QString& message)
{
    m_error       = message;
    m_errorStatus = status();
    notify();
}

void AppController::notify()
{
    if (!m_error.isEmpty() && status() != m_errorStatus)
        m_error.clear();
    emit stateChanged();
}

void AppController::start()
{
    provisionModel();
}

// A download still running for a previous choice is dropped (only the latest
// request is answered).
void AppController::provisionModel()
{
    m_models->provision(m_settings.sttModel);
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
    if (m_dictation->isDictating() != on) {
        notify();   // it did not happen (no microphone, or nothing can be typed): show that
        return;
    }
    if (m_settings.audioFeedback)
        emit cue();
}

void AppController::togglePause()
{
    m_dictation->togglePause();   // its status change sends stateChanged()
}

void AppController::undoLastInjection()
{
    m_dictation->undoLastInjection();   // undoAvailableChanged() sends stateChanged()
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
    // Only push-to-talk reacts to release.
    if (m_settings.hotkeyPushToTalk)
        setDictating(false);
}

void AppController::cancelModelDownload()
{
    m_models->cancel();
}

bool AppController::canDownloadModel() const
{
    return m_models->canDownload(m_settings.sttModel);
}

void AppController::downloadModelAgain()
{
    m_models->download(m_settings.sttModel);
}
