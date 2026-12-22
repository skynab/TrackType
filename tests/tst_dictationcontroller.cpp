#include <QtTest>

#include "dictationcontroller.h"
#include "fakes.h"

// DictationController with fakes for the microphone, the recognizer and the
// focused window: the session's rules (what is typed, retracted and undone,
// and when) without audio hardware or a speech model.

namespace {

using Status = DictationController::Status;

} // namespace

class DictationControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void notReadyUntilModelLoaded();
    void startOpensSourceAndEngine();
    void startFailsWhenMicrophoneCannotOpen();
    void microphoneErrorEndsSession();
    void audioIsFedToEngine();
    void audioReadUntilTheEndReachesTheSession();
    void failedStartIsAnEndedSession();
    void microphoneIsClosedWithTheController();
    void finalIsFormattedAndTyped();
    void commandPlacesCaretAndCannotBeUndone();
    void undoRemovesLastFinal();
    void partialsPreviewedButNotTypedByDefault();
    void livePartialsAreReplacedByFinal();
    void emptyFinalRetractsTheLivePartial();
    void emptyFinalAfterStopRetractsTheLivePartial();
    void pausedFinalsAreNotTyped();
    void finalFlushedAfterStopIsTyped();
    void finalFlushedAfterPausedStopIsNotTyped();
    void latePartialAfterStopIsIgnored();
    void restartBeforeFlushRetractsTheEndedPartial();
    void restartBeforeFlushKeepsTheEndedPause();
    void restartBeforeFlushIgnoresStalePartials();
    void severalEndedSessionsFlushInTurn();
    void injectingFallsBackToListening();
    void undoCountsUserVisibleCharacters();
    void livePartialRetractedByUserVisibleCharacters();
    void loadModelEndsSession();
    void modelLoadFailureIsReported();
    void engineErrorIsForwarded();
    void startFailsWhenNothingCanBeTyped();
    void finalThatCannotBeTypedIsReported();
    void failedFinalAfterStopLeavesTheStatus();
    void failedPartialIsNotRetracted();
    void failedRetractionDoesNotTypeTheFinal();
    void failedUndoIsReported();
    void undoDuringALivePartial();
    void undoBeforeTheEndedSessionsFinal();

private:
    void makeReady();
    QList<Status> statuses() const;

    FakeSource*          m_source = nullptr;
    FakeEngine*          m_engine = nullptr;
    FakeSink*            m_sink   = nullptr;
    DictationController* m_ctl    = nullptr;
    QSignalSpy*          m_status = nullptr;
};

void DictationControllerTest::init()
{
    m_source = new FakeSource;
    m_engine = new FakeEngine;
    m_sink   = new FakeSink;
    m_ctl    = new DictationController(m_source, m_engine, m_sink);
    m_status = new QSignalSpy(m_ctl, &DictationController::statusChanged);
}

void DictationControllerTest::cleanup()
{
    delete m_status;
    delete m_ctl;
    delete m_sink;
    delete m_engine;
    delete m_source;
}

void DictationControllerTest::makeReady()
{
    m_ctl->loadModel(QStringLiteral("model.bin"));
    m_engine->finishLoading();
    m_status->clear();
}

QList<Status> DictationControllerTest::statuses() const
{
    QList<Status> out;
    for (const QList<QVariant>& args : *m_status)
        out << args.at(0).value<Status>();
    return out;
}

void DictationControllerTest::notReadyUntilModelLoaded()
{
    QSignalSpy ready(m_ctl, &DictationController::readyChanged);
    QCOMPARE(m_ctl->status(), Status::Idle);
    QVERIFY(!m_ctl->isReady());

    m_ctl->start();
    QVERIFY(!m_ctl->isDictating());
    QCOMPARE(m_source->starts, 0);

    m_ctl->loadModel(QStringLiteral("model.bin"));
    QCOMPARE(m_engine->loadedPath, QStringLiteral("model.bin"));
    m_engine->finishLoading();
    QVERIFY(m_ctl->isReady());
    QCOMPARE(ready.count(), 1);
    QCOMPARE(ready.at(0).at(0).toBool(), true);
    QCOMPARE(m_ctl->status(), Status::Idle);
    QVERIFY(statuses().isEmpty());   // not dictating before or after
}

void DictationControllerTest::startOpensSourceAndEngine()
{
    makeReady();
    m_ctl->start();
    QVERIFY(m_ctl->isDictating());
    QVERIFY(m_source->isCapturing());
    QVERIFY(m_engine->isRunning());
    QCOMPARE(statuses(), QList<Status>{Status::Listening});

    m_ctl->start();   // already dictating: no second session
    QCOMPARE(m_source->starts, 1);

    m_ctl->stop();
    QVERIFY(!m_ctl->isDictating());
    QVERIFY(!m_source->isCapturing());
    QVERIFY(!m_engine->isRunning());
    QCOMPARE(m_ctl->status(), Status::Idle);
    QCOMPARE(statuses(), (QList<Status>{Status::Listening, Status::Idle}));
}

void DictationControllerTest::startFailsWhenMicrophoneCannotOpen()
{
    makeReady();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    m_source->failToOpen = true;

    m_ctl->start();
    QVERIFY(!m_ctl->isDictating());
    QVERIFY(!m_engine->isRunning());
    QCOMPARE(errors.count(), 1);
    QCOMPARE(errors.at(0).at(0).toString(), QStringLiteral("No microphone found."));
    QVERIFY(statuses().isEmpty());   // still Idle; the error is what shows
}

void DictationControllerTest::microphoneErrorEndsSession()
{
    makeReady();
    m_ctl->start();
    m_status->clear();

    // E.g. switching to a device that cannot open while dictating.
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    emit m_source->captureError(QStringLiteral("Could not open the selected microphone."));

    QVERIFY(!m_ctl->isDictating());
    QVERIFY(!m_engine->isRunning());
    QCOMPARE(statuses(), QList<Status>{Status::Idle});
    QCOMPARE(errors.count(), 1);
}

void DictationControllerTest::audioIsFedToEngine()
{
    makeReady();
    m_ctl->start();
    emit m_source->bufferReady(QByteArray(640, '\0'));
    emit m_source->bufferReady(QByteArray(320, '\1'));
    QCOMPARE(m_engine->fed.size(), 2);
    QCOMPARE(m_engine->fed.at(1).size(), 320);
}

// What the microphone read just before it closed is this session's: the engine
// has it before it is told to stop.
void DictationControllerTest::audioReadUntilTheEndReachesTheSession()
{
    makeReady();
    m_ctl->start();
    m_source->lastRead = QByteArray(640, '\2');
    m_ctl->stop();
    QCOMPARE(m_engine->fed, QList<QByteArray>{m_source->lastRead});
    QVERIFY(!m_engine->isRunning());
}

// The engine is started before the microphone, so one that cannot open leaves
// a session for the engine to flush.  Its stopped() is not the next one's.
void DictationControllerTest::failedStartIsAnEndedSession()
{
    makeReady();
    m_source->failToOpen = true;
    m_ctl->start();
    QCOMPARE(m_engine->stops, 1);

    m_source->failToOpen = false;
    m_ctl->start();
    m_ctl->togglePause();
    m_ctl->stop();
    m_engine->finishStopping();                              // the failed start's
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("late"));   // the paused session's
    QVERIFY(m_sink->text.isEmpty());
    m_engine->finishStopping();
    emit m_engine->finalTranscript(QStringLiteral("now"));
    QCOMPARE(m_sink->text, QStringLiteral("Now"));
}

void DictationControllerTest::microphoneIsClosedWithTheController()
{
    makeReady();
    m_ctl->start();
    delete m_status;
    m_status = nullptr;
    delete m_ctl;
    m_ctl = nullptr;
    QVERIFY(!m_source->isCapturing());
}

void DictationControllerTest::finalIsFormattedAndTyped()
{
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral(" hello there."));
    emit m_engine->finalTranscript(QStringLiteral(" next one"));
    QCOMPARE(m_sink->text, QStringLiteral("Hello there. Next one"));
}

void DictationControllerTest::commandPlacesCaretAndCannotBeUndone()
{
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("Brackets."));
    QCOMPARE(m_sink->ops, (QStringList{QStringLiteral("type:[]"), QStringLiteral("left:1")}));
    QVERIFY(!m_ctl->canUndo());
}

void DictationControllerTest::undoRemovesLastFinal()
{
    makeReady();
    m_ctl->start();
    QSignalSpy undo(m_ctl, &DictationController::undoAvailableChanged);

    emit m_engine->finalTranscript(QStringLiteral("one"));
    emit m_engine->finalTranscript(QStringLiteral("two"));
    QVERIFY(m_ctl->canUndo());
    QCOMPARE(undo.count(), 1);   // only when it changes

    m_ctl->undoLastInjection();
    QCOMPARE(m_sink->text, QStringLiteral("One"));
    QVERIFY(!m_ctl->canUndo());
    QCOMPARE(undo.count(), 2);

    m_ctl->undoLastInjection();   // nothing more to undo
    QCOMPARE(m_sink->text, QStringLiteral("One"));
}

void DictationControllerTest::partialsPreviewedButNotTypedByDefault()
{
    makeReady();
    m_ctl->start();
    QSignalSpy preview(m_ctl, &DictationController::previewChanged);

    emit m_engine->partialTranscript(QStringLiteral(" hello"));
    QCOMPARE(preview.count(), 1);
    QCOMPARE(preview.at(0).at(0).toString(), QStringLiteral("Hello"));
    QCOMPARE(m_ctl->status(), Status::Transcribing);
    QVERIFY(m_sink->ops.isEmpty());

    emit m_engine->finalTranscript(QStringLiteral(" hello world"));
    QCOMPARE(preview.last().at(0).toString(), QString());   // hidden
    QCOMPARE(m_sink->text, QStringLiteral("Hello world"));
}

void DictationControllerTest::livePartialsAreReplacedByFinal()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();

    emit m_engine->partialTranscript(QStringLiteral(" hel"));
    emit m_engine->partialTranscript(QStringLiteral(" hello wor"));
    emit m_engine->finalTranscript(QStringLiteral(" hello world."));

    QCOMPARE(m_sink->ops, (QStringList{
        QStringLiteral("type:Hel"),
        QStringLiteral("bs:3"), QStringLiteral("type:Hello wor"),
        QStringLiteral("bs:9"), QStringLiteral("type:Hello world."),
    }));
    QCOMPARE(m_sink->text, QStringLiteral("Hello world."));
}

// A noise previewed as words turns out to be nothing: its text goes, and what
// was typed before can still be undone.
void DictationControllerTest::emptyFinalRetractsTheLivePartial()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("Hello."));
    QSignalSpy preview(m_ctl, &DictationController::previewChanged);
    emit m_engine->partialTranscript(QStringLiteral("(cough)"));
    QCOMPARE(m_ctl->status(), Status::Transcribing);

    emit m_engine->finalTranscript(QString());
    QCOMPARE(m_sink->text, QStringLiteral("Hello."));
    QCOMPARE(m_ctl->status(), Status::Listening);
    QCOMPARE(preview.last().at(0).toString(), QString());

    m_ctl->undoLastInjection();
    QCOMPARE(m_sink->text, QString());
}

void DictationControllerTest::emptyFinalAfterStopRetractsTheLivePartial()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    emit m_engine->partialTranscript(QStringLiteral("(cough)"));
    m_ctl->stop();
    m_status->clear();

    emit m_engine->finalTranscript(QString());
    m_engine->finishStopping();
    QCOMPARE(m_sink->text, QString());
    QVERIFY(statuses().isEmpty());   // stays Idle
}

void DictationControllerTest::pausedFinalsAreNotTyped()
{
    makeReady();
    m_ctl->start();
    m_ctl->togglePause();
    QVERIFY(m_ctl->isPaused());
    QCOMPARE(m_ctl->status(), Status::Paused);

    emit m_engine->finalTranscript(QStringLiteral("secret."));
    QVERIFY(m_sink->ops.isEmpty());
    QCOMPARE(m_ctl->status(), Status::Paused);   // partials/finals don't override it

    m_ctl->togglePause();
    QCOMPARE(m_ctl->status(), Status::Listening);
    emit m_engine->finalTranscript(QStringLiteral("public"));
    // Formatting followed the paused text too: a new sentence, after a space.
    QCOMPARE(m_sink->text, QStringLiteral(" Public"));
}

void DictationControllerTest::finalFlushedAfterStopIsTyped()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    emit m_engine->partialTranscript(QStringLiteral(" last wor"));
    m_ctl->stop();
    m_status->clear();

    // The engine finalizes the utterance that was open when dictation stopped.
    emit m_engine->finalTranscript(QStringLiteral(" last words"));
    QCOMPARE(m_sink->text, QStringLiteral("Last words"));
    QVERIFY(statuses().isEmpty());   // stays Idle, not "Injecting"
}

void DictationControllerTest::finalFlushedAfterPausedStopIsNotTyped()
{
    makeReady();
    m_ctl->start();
    m_ctl->togglePause();
    m_ctl->stop();
    QVERIFY(!m_ctl->isPaused());   // only while dictating

    emit m_engine->finalTranscript(QStringLiteral("not for typing"));
    QVERIFY(m_sink->ops.isEmpty());
    m_engine->finishStopping();

    // The next session starts unpaused.
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("typed"));
    QCOMPARE(m_sink->text, QStringLiteral("Typed"));
}

void DictationControllerTest::latePartialAfterStopIsIgnored()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    m_ctl->stop();
    m_status->clear();
    QSignalSpy preview(m_ctl, &DictationController::previewChanged);

    emit m_engine->partialTranscript(QStringLiteral("stale"));
    QVERIFY(m_sink->ops.isEmpty());
    QCOMPARE(preview.count(), 0);
    QVERIFY(statuses().isEmpty());
}

// Dictation restarted (a quick push-to-talk tap) before the engine flushed
// the utterance that was open: its final replaces the ended session's live
// partial, and the new session starts formatting afresh.
void DictationControllerTest::restartBeforeFlushRetractsTheEndedPartial()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    emit m_engine->partialTranscript(QStringLiteral(" last wor"));
    QCOMPARE(m_sink->text, QStringLiteral("Last wor"));
    m_ctl->stop();
    m_ctl->start();
    QVERIFY(m_ctl->isDictating());
    m_status->clear();

    emit m_engine->finalTranscript(QStringLiteral(" last words"));
    QCOMPARE(m_sink->text, QStringLiteral("Last words"));
    QVERIFY(statuses().isEmpty());   // the new session's status is left alone
    m_engine->finishStopping();

    emit m_engine->partialTranscript(QStringLiteral(" next"));
    emit m_engine->finalTranscript(QStringLiteral(" next one"));
    QCOMPARE(m_sink->text, QStringLiteral("Last wordsNext one"));
    QCOMPARE(m_ctl->status(), Status::Injecting);
}

void DictationControllerTest::restartBeforeFlushKeepsTheEndedPause()
{
    makeReady();
    m_ctl->start();
    m_ctl->togglePause();
    m_ctl->stop();
    m_ctl->start();
    QVERIFY(!m_ctl->isPaused());

    emit m_engine->finalTranscript(QStringLiteral("not for typing"));
    QVERIFY(m_sink->ops.isEmpty());
    m_engine->finishStopping();

    emit m_engine->finalTranscript(QStringLiteral("typed"));
    QCOMPARE(m_sink->text, QStringLiteral("Typed"));
}

// Partials before the ended session's stopped() come from audio it fed.
void DictationControllerTest::restartBeforeFlushIgnoresStalePartials()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    m_ctl->stop();
    m_ctl->start();
    QSignalSpy preview(m_ctl, &DictationController::previewChanged);

    emit m_engine->partialTranscript(QStringLiteral("stale"));
    QVERIFY(m_sink->ops.isEmpty());
    QCOMPARE(preview.count(), 0);
    m_engine->finishStopping();

    emit m_engine->partialTranscript(QStringLiteral("fresh"));
    QCOMPARE(m_sink->text, QStringLiteral("Fresh"));
    QCOMPARE(preview.count(), 1);
}

// Each ended session's final goes by its own rules, in the order they ended.
void DictationControllerTest::severalEndedSessionsFlushInTurn()
{
    makeReady();
    m_ctl->start();
    m_ctl->togglePause();   // first session: paused
    m_ctl->stop();
    m_ctl->start();         // second session: typing
    m_ctl->stop();
    m_ctl->start();         // third session: current

    emit m_engine->finalTranscript(QStringLiteral("first"));
    m_engine->finishStopping();
    QVERIFY(m_sink->ops.isEmpty());

    emit m_engine->finalTranscript(QStringLiteral("second"));
    m_engine->finishStopping();
    QCOMPARE(m_sink->text, QStringLiteral("Second"));

    emit m_engine->finalTranscript(QStringLiteral("third"));
    QCOMPARE(m_sink->text, QStringLiteral("SecondThird"));
    QCOMPARE(m_ctl->status(), Status::Injecting);
}

void DictationControllerTest::injectingFallsBackToListening()
{
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("hi"));
    QCOMPARE(m_ctl->status(), Status::Injecting);
    QTRY_COMPARE(m_ctl->status(), Status::Listening);
}

// An emoji is two QChars but one Backspace: undo must not eat the text before it.
void DictationControllerTest::undoCountsUserVisibleCharacters()
{
    const QString grin = QString::fromUtf8("\xF0\x9F\x98\x80");   // U+1F600
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("keep"));
    emit m_engine->finalTranscript(QStringLiteral("ok ") + grin);
    QCOMPARE(m_sink->text, QStringLiteral("Keep ok ") + grin);

    m_ctl->undoLastInjection();
    QCOMPARE(m_sink->ops.last(), QStringLiteral("bs:5"));   // " ok " + emoji
    QCOMPARE(m_sink->text, QStringLiteral("Keep"));
}

void DictationControllerTest::livePartialRetractedByUserVisibleCharacters()
{
    const QString grin = QString::fromUtf8("\xF0\x9F\x98\x80");
    makeReady();
    m_ctl->setInjectPartials(true);
    m_ctl->start();
    emit m_engine->partialTranscript(grin + grin);
    emit m_engine->finalTranscript(QStringLiteral("done"));
    QVERIFY(m_sink->ops.contains(QStringLiteral("bs:2")));
    QCOMPARE(m_sink->text, QStringLiteral("Done"));
}

void DictationControllerTest::loadModelEndsSession()
{
    makeReady();
    m_ctl->start();
    m_status->clear();
    QSignalSpy ready(m_ctl, &DictationController::readyChanged);

    m_ctl->loadModel(QStringLiteral("other.bin"));
    QVERIFY(!m_ctl->isDictating());
    QVERIFY(!m_ctl->isReady());
    QVERIFY(!m_source->isCapturing());
    QCOMPARE(m_engine->stops, 1);   // flushes the open utterance first
    QCOMPARE(statuses(), QList<Status>{Status::Idle});
    QCOMPARE(ready.count(), 1);
    QCOMPARE(ready.at(0).at(0).toBool(), false);

    m_ctl->start();   // not until the new model is in
    QVERIFY(!m_ctl->isDictating());

    m_engine->finishLoading();
    QVERIFY(m_ctl->isReady());
    QCOMPARE(ready.count(), 2);
}

// A model that fails while dictating with the one before: the session ends,
// then the failure is reported, so it is what the user is left looking at.
void DictationControllerTest::modelLoadFailureIsReported()
{
    makeReady();
    m_ctl->start();
    m_status->clear();

    QList<QString> order;   // status, readiness and failure, in the order emitted
    connect(m_ctl, &DictationController::statusChanged, m_ctl,
            [&](Status s){ order << QString::fromLatin1(QMetaEnum::fromType<Status>().valueToKey(int(s))); });
    connect(m_ctl, &DictationController::readyChanged, m_ctl,
            [&](bool r){ order << (r ? QStringLiteral("ready") : QStringLiteral("not ready")); });
    connect(m_ctl, &DictationController::modelLoadFailed, m_ctl,
            [&](const QString& msg){ order << msg; });
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);

    emit m_engine->modelLoadFailed(QStringLiteral("Failed to load speech model: broken.bin"));
    QCOMPARE(m_ctl->status(), Status::Idle);
    QVERIFY(!m_ctl->isDictating());
    QVERIFY(!m_ctl->isReady());
    QCOMPARE(order, (QList<QString>{QStringLiteral("Idle"), QStringLiteral("not ready"),
                                   QStringLiteral("Failed to load speech model: broken.bin")}));
    QCOMPARE(errors.count(), 0);   // reported as a model failure only

    m_ctl->start();
    QVERIFY(!m_ctl->isDictating());

    // Another model can still be loaded afterwards.
    m_ctl->loadModel(QStringLiteral("model.bin"));
    QVERIFY(!m_ctl->isReady());
    m_engine->finishLoading();
    QVERIFY(m_ctl->isReady());
}

void DictationControllerTest::engineErrorIsForwarded()
{
    makeReady();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    emit m_engine->errorOccurred(QStringLiteral("Speech recognition failed."));
    QCOMPARE(errors.count(), 1);
    QVERIFY(m_ctl->isReady());   // recognition errors keep the model
}

void DictationControllerTest::startFailsWhenNothingCanBeTyped()
{
    makeReady();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    m_sink->problem = QStringLiteral("No permission.");
    m_ctl->start();
    QVERIFY(!m_ctl->isDictating());
    QCOMPARE(m_source->starts, 0);   // the microphone is never opened
    QCOMPARE(errors.count(), 1);
    QCOMPARE(errors.at(0).at(0).toString(), QStringLiteral("No permission."));
    QVERIFY(statuses().isEmpty());

    m_sink->problem.clear();   // granted: the next start works
    m_ctl->start();
    QVERIFY(m_ctl->isDictating());
}

void DictationControllerTest::finalThatCannotBeTypedIsReported()
{
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("one"));
    QTRY_COMPARE(m_ctl->status(), Status::Listening);
    m_status->clear();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);

    m_sink->refusal = QStringLiteral("Refused.");
    emit m_engine->partialTranscript(QStringLiteral("two"));
    // The error comes after the status, or it would be cleared with it.
    connect(m_ctl, &DictationController::errorOccurred, this, [this]{
        QCOMPARE(m_ctl->status(), Status::Listening);
    });
    emit m_engine->finalTranscript(QStringLiteral("two"));
    QCOMPARE(statuses(), (QList<Status>{Status::Transcribing, Status::Listening}));   // no Injecting
    QCOMPARE(errors.count(), 1);
    QCOMPARE(errors.at(0).at(0).toString(), QStringLiteral("Refused."));
    QVERIFY(!m_ctl->canUndo());
    QVERIFY(m_ctl->isDictating());

    m_sink->refusal.clear();   // the session goes on
    emit m_engine->finalTranscript(QStringLiteral("three"));
    QCOMPARE(m_ctl->status(), Status::Injecting);
    QCOMPARE(m_sink->text, QStringLiteral("One three"));
    QVERIFY(m_ctl->canUndo());
    QCOMPARE(errors.count(), 1);
}

void DictationControllerTest::failedFinalAfterStopLeavesTheStatus()
{
    makeReady();
    m_ctl->start();
    m_ctl->stop();
    m_status->clear();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    m_sink->refusal = QStringLiteral("Refused.");
    emit m_engine->finalTranscript(QStringLiteral("late"));
    QCOMPARE(errors.count(), 1);
    QVERIFY(statuses().isEmpty());
    QCOMPARE(m_ctl->status(), Status::Idle);
}

// A live partial that never reached the window must not be deleted from it:
// the Backspaces would eat the user's own text.
void DictationControllerTest::failedPartialIsNotRetracted()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    m_sink->text = QStringLiteral("mine");

    m_sink->refusal = QStringLiteral("Refused.");
    emit m_engine->partialTranscript(QStringLiteral("hel"));
    QCOMPARE(errors.count(), 0);   // the final reports, not each partial
    m_sink->refusal.clear();
    emit m_engine->finalTranscript(QStringLiteral("hello"));
    QCOMPARE(m_sink->ops, QStringList{QStringLiteral("type:Hello")});
    QCOMPARE(m_sink->text, QStringLiteral("mineHello"));
}

void DictationControllerTest::failedRetractionDoesNotTypeTheFinal()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);

    emit m_engine->partialTranscript(QStringLiteral("hel"));
    m_sink->refusal = QStringLiteral("Refused.");
    emit m_engine->partialTranscript(QStringLiteral("hell"));   // "Hel" stays on screen
    m_sink->refusal.clear();
    emit m_engine->partialTranscript(QStringLiteral("hello"));
    QCOMPARE(m_sink->text, QStringLiteral("Hello"));            // ...and is replaced

    m_sink->refusal = QStringLiteral("Refused.");
    emit m_engine->finalTranscript(QStringLiteral("hello."));
    QCOMPARE(m_sink->text, QStringLiteral("Hello"));
    QCOMPARE(errors.count(), 1);
}

void DictationControllerTest::failedUndoIsReported()
{
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("one"));
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    m_sink->refusal = QStringLiteral("Refused.");
    m_ctl->undoLastInjection();
    QCOMPARE(errors.count(), 1);
    QVERIFY(!m_ctl->canUndo());
}

// Backspace deletes at the caret, where the partial is: undo takes both, and
// the final types its own text again.
void DictationControllerTest::undoDuringALivePartial()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_sink->text = QStringLiteral("Mine|");
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("hello there."));
    emit m_engine->partialTranscript(QStringLiteral("next bit"));
    QSignalSpy undo(m_ctl, &DictationController::undoAvailableChanged);

    m_ctl->undoLastInjection();
    QCOMPARE(m_sink->text, QStringLiteral("Mine|"));
    QVERIFY(!m_ctl->canUndo());
    QCOMPARE(undo.count(), 1);

    emit m_engine->finalTranscript(QStringLiteral("next bit done."));
    QCOMPARE(m_sink->text, QStringLiteral("Mine| Next bit done."));
    m_ctl->undoLastInjection();
    QCOMPARE(m_sink->text, QStringLiteral("Mine|"));
}

// The partial of a session that was stopped is still on screen until its final
// comes, even once a new session has started.
void DictationControllerTest::undoBeforeTheEndedSessionsFinal()
{
    m_ctl->setInjectPartials(true);
    makeReady();
    m_ctl->start();
    emit m_engine->finalTranscript(QStringLiteral("one."));
    emit m_engine->partialTranscript(QStringLiteral("two"));
    m_ctl->stop();
    m_ctl->start();

    m_ctl->undoLastInjection();
    QCOMPARE(m_sink->text, QString());
    emit m_engine->finalTranscript(QStringLiteral("two."));
    m_engine->finishStopping();
    QCOMPARE(m_sink->text, QStringLiteral(" Two."));
}

QTEST_GUILESS_MAIN(DictationControllerTest)
#include "tst_dictationcontroller.moc"
