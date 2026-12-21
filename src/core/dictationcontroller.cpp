#include "dictationcontroller.h"

#include "keystrokes.h"
#include "pcmsource.h"
#include "sttengine.h"
#include "textsink.h"

#include "logging.h"

#include <QTimer>

DictationController::DictationController(PcmSource* source, SttEngine* engine,
                                         TextSink* sink, QObject* parent)
    : QObject(parent)
    , m_source(source)
    , m_engine(engine)
    , m_sink(sink)
    , m_modelReady(engine->isModelLoaded())
{
    // The contiguous capture stream goes straight to the recognizer; its VAD
    // splits utterances and decides when to finalize.
    connect(m_source, &PcmSource::bufferReady, m_engine, &SttEngine::feedAudio);
    connect(m_source, &PcmSource::captureError, this, &DictationController::onCaptureError);

    connect(m_engine, &SttEngine::modelLoaded,       this, &DictationController::onModelLoaded);
    connect(m_engine, &SttEngine::modelLoadFailed,   this, &DictationController::onModelLoadFailed);
    connect(m_engine, &SttEngine::partialTranscript, this, &DictationController::onPartial);
    connect(m_engine, &SttEngine::finalTranscript,   this, &DictationController::onFinal);
    connect(m_engine, &SttEngine::errorOccurred, this, [this](const QString& msg){
        qCWarning(lcStt, "recognition error: %s", qUtf8Printable(msg));
        emit errorOccurred(msg);
    });
}

DictationController::Status DictationController::status() const
{
    if (!m_dictating)
        return Status::Idle;
    return m_paused ? Status::Paused : m_activity;
}

template <typename Change>
void DictationController::changeStatus(Change&& change)
{
    const Status before = status();
    change();
    if (status() != before)
        emit statusChanged(status());
}

void DictationController::setActivity(Status activity)
{
    changeStatus([&]{ m_activity = activity; });
}

void DictationController::setReady(bool ready)
{
    if (ready == m_modelReady)
        return;
    m_modelReady = ready;
    emit readyChanged(ready);
}

void DictationController::loadModel(const QString& path)
{
    // Stop first: the engine finishes the open utterance with the old model
    // (its flush is queued ahead of the load), and nothing is fed while the
    // new model loads.
    if (m_dictating)
        endSession();
    setReady(false);
    m_engine->loadModel(path);
}

void DictationController::start()
{
    if (!m_modelReady || m_dictating)
        return;

    // Fresh session: formatting, partial bookkeeping and pause start over.
    m_processor.reset();
    m_pendingPartialLen = 0;
    m_paused = false;

    m_source->start();                 // open the mic
    if (!m_source->isCapturing())      // captureError() was already emitted
        return;
    m_engine->start();
    if (!m_engine->isRunning()) {      // the engine reported why
        m_source->stop();
        return;
    }
    changeStatus([this]{
        m_dictating = true;
        m_activity  = Status::Listening;
    });
}

void DictationController::stop()
{
    if (m_dictating)
        endSession();
}

void DictationController::endSession()
{
    m_engine->stop();
    m_source->stop();
    changeStatus([this]{ m_dictating = false; });
    // m_pendingPartialLen and m_paused are deliberately kept until the next
    // session starts: the engine flushes the utterance that was still open,
    // and that final must retract the live partial it replaces and must not
    // be typed if typing was paused.
    emit previewChanged(QString());
}

void DictationController::togglePause()
{
    if (!m_dictating)
        return;   // pause only matters during a session
    changeStatus([this]{
        m_paused   = !m_paused;
        m_activity = Status::Listening;   // on resuming
    });
    if (m_paused)
        emit previewChanged(QString());
}

void DictationController::undoLastInjection()
{
    if (m_lastInjectedLen <= 0)
        return;
    m_sink->sendBackspaces(m_lastInjectedLen);
    setLastInjected(0);
}

void DictationController::onModelLoaded()
{
    qCInfo(lcStt, "model loaded, ready to dictate");
    setReady(true);
}

void DictationController::onModelLoadFailed(const QString& message)
{
    qCWarning(lcStt, "%s", qUtf8Printable(message));
    if (m_dictating)
        endSession();
    setReady(false);
    // After the status, so the error is what the user is left looking at.
    emit modelLoadFailed(message);
}

void DictationController::onCaptureError(const QString& message)
{
    qCWarning(lcAudio, "capture error: %s", qUtf8Printable(message));
    if (m_dictating)
        endSession();
    // After the status, so the error is what the user is left looking at.
    emit errorOccurred(message);
}

void DictationController::onPartial(const QString& raw)
{
    qCInfo(lcTranscript, "partial > %s", qUtf8Printable(raw));
    if (!m_dictating)
        return;   // one already on its way when the session ended

    // Always preview the would-be-typed text, even while paused.
    const QString shown = m_processor.previewPartial(raw);
    emit previewChanged(shown);
    if (m_paused)
        return;
    setActivity(Status::Transcribing);

    // Typing partials live is opt-in.
    if (!m_injectPartials)
        return;
    if (m_pendingPartialLen > 0)
        m_sink->sendBackspaces(m_pendingPartialLen);
    m_sink->typeText(shown);
    m_pendingPartialLen = Keystrokes::count(shown);
}

void DictationController::onFinal(const QString& raw)
{
    qCInfo(lcTranscript, "final > %s", qUtf8Printable(raw));
    emit previewChanged(QString());   // committed → drop the preview

    // Retract any live partial before committing the finalized text.
    if (m_pendingPartialLen > 0) {
        m_sink->sendBackspaces(m_pendingPartialLen);
        m_pendingPartialLen = 0;
    }

    // Processed even while paused, so formatting (capitalization, spacing)
    // follows what was said.
    const TranscriptProcessor::Result r = m_processor.processFinal(raw);
    if (m_paused || r.text.isEmpty())
        return;

    m_sink->typeText(r.text);
    if (r.cursorBack > 0)
        m_sink->moveCursorLeft(r.cursorBack);
    // Undo removes the inserted text; skip it for caret-repositioned commands
    // (e.g. brackets) where a plain backspace count would be wrong.
    setLastInjected(r.cursorBack == 0 ? Keystrokes::count(r.text) : 0);

    // The last utterance of a session arrives just after the user stopped
    // (the engine flushes it on stop); leave the Idle/error status alone then.
    if (m_dictating) {
        setActivity(Status::Injecting);
        QTimer::singleShot(kInjectingMs, this, [this]{
            if (m_activity == Status::Injecting)
                setActivity(Status::Listening);
        });
    }
}

void DictationController::setLastInjected(int length)
{
    const bool could = canUndo();
    m_lastInjectedLen = length;
    if (canUndo() != could)
        emit undoAvailableChanged(canUndo());
}
