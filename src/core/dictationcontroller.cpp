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
    // splits utterances and decides when to finalize.  Straight from the thread
    // that reads the microphone (feedAudio() may be called from any), so
    // recognition keeps up while this one is busy, typing say.
    connect(m_source, &PcmSource::bufferReady, m_engine, &SttEngine::feedAudio,
            Qt::DirectConnection);
    connect(m_source, &PcmSource::captureError, this, &DictationController::onCaptureError);

    connect(m_engine, &SttEngine::modelLoaded,       this, &DictationController::onModelLoaded);
    connect(m_engine, &SttEngine::modelLoadFailed,   this, &DictationController::onModelLoadFailed);
    connect(m_engine, &SttEngine::partialTranscript, this, &DictationController::onPartial);
    connect(m_engine, &SttEngine::finalTranscript,   this, &DictationController::onFinal);
    connect(m_engine, &SttEngine::stopped,           this, &DictationController::onStopped);
    connect(m_engine, &SttEngine::errorOccurred, this, [this](const QString& msg){
        qCWarning(lcStt, "recognition error: %s", qUtf8Printable(msg));
        emit errorOccurred(msg);
    });
}

DictationController::~DictationController()
{
    // Audio reaches the engine on the source's thread, and the engine may go
    // next: none may still be coming.
    if (m_dictating)
        m_source->stop();
}

DictationController::Status DictationController::status() const
{
    if (!m_dictating)
        return Status::Idle;
    return m_session.paused ? Status::Paused : m_activity;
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

    // Say so now, not after the user has dictated a paragraph into nothing.
    const QString problem = m_sink->prepare();
    if (!problem.isEmpty()) {
        reportTypingFailure(problem);
        return;
    }

    // Fresh session: formatting, partial bookkeeping and pause start over.
    // A session still being flushed has its own copy (m_ending).
    m_session.processor.reset();
    m_session.pendingPartialLen = 0;
    m_session.paused = false;

    // The engine first: the source's first buffers go straight to it, maybe
    // before m_source->start() returns.
    m_engine->start();
    if (!m_engine->isRunning())        // the engine reported why
        return;
    m_source->start();                 // open the mic
    if (!m_source->isCapturing()) {    // captureError() was already emitted
        m_engine->stop();
        m_ending.push_back(m_session);   // until its stopped(), like any other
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
    // The engine flushes the utterance that was still open: its final arrives
    // after this returns, perhaps once a new session has started, and must
    // retract this session's live partial and not be typed if this session
    // was paused.  So the session is kept until the engine's stopped().  An
    // engine that was not running flushes nothing and sends no stopped().
    // The source goes first: all it read is with the engine by then, and none
    // can come after the flush, where it would be the next session's.
    m_source->stop();
    const bool flushing = m_engine->isRunning();
    m_engine->stop();
    if (flushing)
        m_ending.push_back(m_session);
    changeStatus([this]{ m_dictating = false; });
    emit previewChanged(QString());
}

void DictationController::togglePause()
{
    if (!m_dictating)
        return;   // pause only matters during a session
    changeStatus([this]{
        m_session.paused = !m_session.paused;
        m_activity       = Status::Listening;   // on resuming
    });
    if (m_session.paused)
        emit previewChanged(QString());
}

void DictationController::undoLastInjection()
{
    if (m_lastInjectedLen <= 0)
        return;
    const QString error = m_sink->sendBackspaces(m_lastInjectedLen);
    setLastInjected(0);
    if (!error.isEmpty())
        reportTypingFailure(error);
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
    // One already on its way when the session ended, or from audio an ended
    // session fed (the engine decodes it before the flush that stopped()
    // follows), even if a new session has started since.
    if (!m_dictating || !m_ending.empty())
        return;

    // Always preview the would-be-typed text, even while paused.
    const QString shown = m_session.processor.previewPartial(raw);
    emit previewChanged(shown);
    if (m_session.paused)
        return;
    setActivity(Status::Transcribing);

    // Typing partials live is opt-in.
    if (!m_injectPartials)
        return;
    // A failure is not reported here: partials come every second or so, and the
    // final, which matters, reports its own.
    if (m_session.pendingPartialLen > 0
        && !m_sink->sendBackspaces(m_session.pendingPartialLen).isEmpty())
        return;   // the previous partial is still on screen
    m_session.pendingPartialLen =
        m_sink->typeText(shown).isEmpty() ? Keystrokes::count(shown) : 0;
}

void DictationController::onFinal(const QString& raw)
{
    qCInfo(lcTranscript, "final > %s", qUtf8Printable(raw));
    emit previewChanged(QString());   // committed → drop the preview

    // Until the engine's stopped(), a final is the ended session's, even if
    // a new session has started since.
    const bool current = m_ending.empty();
    Session& session = current ? m_session : m_ending.front();

    // Retract any live partial before committing the finalized text.
    QString error;
    if (session.pendingPartialLen > 0) {
        error = m_sink->sendBackspaces(session.pendingPartialLen);
        session.pendingPartialLen = 0;
    }

    // Processed even while paused, so formatting (capitalization, spacing)
    // follows what was said.
    const TranscriptProcessor::Result r = session.processor.processFinal(raw);
    if (error.isEmpty()) {
        if (session.paused || r.text.isEmpty())
            return;
        error = m_sink->typeText(r.text);
        if (error.isEmpty() && r.cursorBack > 0)
            error = m_sink->moveCursorLeft(r.cursorBack);
    }
    if (!error.isEmpty()) {
        // What is before the caret is unknown now, so there is nothing that is
        // safe to undo.
        setLastInjected(0);
        if (m_dictating && current)
            setActivity(Status::Listening);
        reportTypingFailure(error);
        return;
    }
    // Undo removes the inserted text; skip it for caret-repositioned commands
    // (e.g. brackets) where a plain backspace count would be wrong.
    setLastInjected(r.cursorBack == 0 ? Keystrokes::count(r.text) : 0);

    // The last utterance of a session arrives just after the user stopped
    // (the engine flushes it on stop); leave the status alone then, whether
    // Idle, an error or a new session's.
    if (m_dictating && current) {
        setActivity(Status::Injecting);
        QTimer::singleShot(kInjectingMs, this, [this]{
            if (m_activity == Status::Injecting)
                setActivity(Status::Listening);
        });
    }
}

void DictationController::onStopped()
{
    // The oldest ended session's last final has come: it is done.
    if (!m_ending.empty())
        m_ending.pop_front();
}

// Call it after any status change, so the error is what the user is left
// looking at.
void DictationController::reportTypingFailure(const QString& message)
{
    qCWarning(lcInject, "could not type: %s", qUtf8Printable(message));
    emit errorOccurred(message);
}

void DictationController::setLastInjected(int length)
{
    const bool could = canUndo();
    m_lastInjectedLen = length;
    if (canUndo() != could)
        emit undoAvailableChanged(canUndo());
}
