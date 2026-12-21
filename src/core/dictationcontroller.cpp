#include "dictationcontroller.h"

#include "keystrokes.h"
#include "pcmsource.h"
#include "sttengine.h"
#include "textsink.h"

#include <QLoggingCategory>
#include <QTimer>

// What the user dictated is private: it is logged only when asked for, e.g.
// QT_LOGGING_RULES="tracktype.transcript.info=true".
Q_LOGGING_CATEGORY(lcTranscript, "tracktype.transcript", QtWarningMsg)

DictationController::DictationController(PcmSource* source, SttEngine* engine,
                                         TextSink* sink, QObject* parent)
    : QObject(parent)
    , m_source(source)
    , m_engine(engine)
    , m_sink(sink)
    , m_modelReady(engine->isModelLoaded())
    , m_status(m_modelReady ? Status::Ready : Status::Unavailable)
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
        qWarning("TrackType STT error: %s", qUtf8Printable(msg));
        emit errorOccurred(msg);
    });
}

void DictationController::loadModel(const QString& path)
{
    // Stop first: the engine finishes the open utterance with the old model
    // (its flush is queued ahead of the load), and nothing is fed while the
    // new model loads.
    if (m_dictating)
        endSession();
    m_modelReady = false;
    m_engine->loadModel(path);
    setStatus(Status::Unavailable);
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
    m_dictating = true;
    setStatus(Status::Listening);
}

void DictationController::stop()
{
    if (!m_dictating)
        return;
    endSession();
    setStatus(Status::Ready);
}

void DictationController::endSession()
{
    m_engine->stop();
    m_source->stop();
    m_dictating = false;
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
    m_paused = !m_paused;
    if (m_paused)
        emit previewChanged(QString());
    setStatus(m_paused ? Status::Paused : Status::Listening);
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
    qInfo("TrackType STT: model loaded — ready to dictate.");
    m_modelReady = true;
    if (!m_dictating)
        setStatus(Status::Ready);
}

void DictationController::onModelLoadFailed(const QString& message)
{
    qWarning("TrackType STT: %s", qUtf8Printable(message));
    if (m_dictating)
        endSession();
    m_modelReady = false;
    setStatus(Status::NoModel);
    // After the status, so the error is what the user is left looking at.
    emit modelLoadFailed(message);
}

void DictationController::onCaptureError(const QString& message)
{
    qWarning("TrackType audio error: %s", qUtf8Printable(message));
    if (m_dictating) {
        endSession();
        setStatus(Status::Ready);
    }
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
    setStatus(Status::Transcribing);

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
    // (the engine flushes it on stop); leave the Ready/error status alone then.
    if (m_dictating) {
        setStatus(Status::Injecting);
        QTimer::singleShot(kInjectingMs, this, [this]{
            if (m_dictating && !m_paused && m_status == Status::Injecting)
                setStatus(Status::Listening);
        });
    }
}

void DictationController::setStatus(Status status)
{
    m_status = status;
    emit statusChanged(status);
}

void DictationController::setLastInjected(int length)
{
    const bool could = canUndo();
    m_lastInjectedLen = length;
    if (canUndo() != could)
        emit undoAvailableChanged(canUndo());
}
