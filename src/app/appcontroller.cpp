#include "appcontroller.h"

#include "dictationcontroller.h"
#include "logging.h"
#include "modelprovisioner.h"
#include "pcmsource.h"
#include "sttengine.h"
#include "textsink.h"
#include "transcripthistory.h"

#include <QSettings>

AppController::AppController(PcmSource* source, SttEngine* engine, TextSink* sink,
                             ModelProvisioner* models, const ModelCatalog* catalog,
                             QSettings* store, QObject* parent)
    : QObject(parent)
    , m_source(source)
    , m_engine(engine)
    , m_sink(sink)
    , m_models(models)
    , m_catalog(catalog)
    , m_store(store)
    , m_dictation(new DictationController(source, engine, sink, this))
    , m_history(new TranscriptHistory(this))
    , m_needsSetup(AppSettings::isNew(*store))
    , m_settings(AppSettings::load(*store).normalized(*catalog))
    , m_model(modelToUse())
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
    connect(m_dictation, &DictationController::textDictated,
            m_history, &TranscriptHistory::add);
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
    m_models->provision(m_model);
}

ModelInfo AppController::modelToUse() const
{
    const ModelInfo model = m_catalog->modelInfo(m_settings.sttModel);
    if (model.name != m_settings.sttModel)
        qCWarning(lcModels, "the chosen model %s is not there: using %s",
                  qUtf8Printable(m_settings.sttModel), qUtf8Printable(model.name));
    return model;
}

void AppController::applySettings(const AppSettings& settings)
{
    const AppSettings old = m_settings;
    m_settings = settings.normalized(*m_catalog);
    m_settings.save(*m_store);
    pushSettings(&old);
    emit settingsApplied(old);
}

void AppController::finishSetup()
{
    if (!m_needsSetup)
        return;
    m_needsSetup = false;
    applySettings(m_settings);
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

    // Looked up again each time: a file of the user's may be back, or gone.
    const QString oldModel = m_model.name;
    if (old)
        m_model = modelToUse();
    // The chosen language may be for a model that is missing.
    const QString language = m_model.multilingual ? s.sttLanguage : QStringLiteral("en");

    // The microphone and the recognizer's language restart or reconfigure
    // something, so they are handed on only when they change.
    if (!old || s.inputDevice != old->inputDevice)
        m_source->setInputDevice(s.inputDevice);
    if (!old || language != m_speechLanguage) {
        m_speechLanguage = language;
        m_engine->setLanguage(language);
    }
    if (!old || s.vocabulary != old->vocabulary)
        m_engine->setVocabulary(s.vocabulary);

    // Plain values, read at the next use.
    m_sink->setInjectionMode(s.injectionMode);
    m_dictation->setInjectPartials(s.injectPartials);
    m_dictation->setAutoFormat(s.autoFormat);
    m_dictation->setCommands(s.commands);
    m_dictation->setInlineCommands(s.inlineCommands);
    m_history->setEnabled(s.keepHistory);

    // At first the model waits for start(); later a different one is fetched
    // and loaded now.  A download still running for the previous one is dropped
    // (only the latest request is answered).
    if (old && m_model.name != oldModel)
        m_models->provision(m_model);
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
    return !m_model.url.isEmpty();
}

void AppController::downloadModelAgain()
{
    m_models->download(m_model);
}
