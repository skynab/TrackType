#include <QtTest>

#include "dictationcontroller.h"
#include "pcmsource.h"
#include "sttengine.h"
#include "textsink.h"

// DictationController with fakes for the microphone, the recognizer and the
// focused window: the session's rules (what is typed, retracted and undone,
// and when) without audio hardware or a speech model.

namespace {

class FakeSource : public PcmSource
{
public:
    bool failToOpen = false;
    int  starts = 0;

    bool isCapturing() const override { return m_capturing; }
    void start() override
    {
        ++starts;
        if (failToOpen) {
            emit captureError(QStringLiteral("No microphone found."));
            return;
        }
        m_capturing = true;
    }
    void stop() override { m_capturing = false; }

private:
    bool m_capturing = false;
};

class FakeEngine : public SttEngine
{
public:
    QString           loadedPath;
    QList<QByteArray> fed;
    int               stops = 0;

    void loadModel(const QString& path) override { m_loaded = false; loadedPath = path; }
    bool isModelLoaded() const override { return m_loaded; }
    bool isRunning() const override     { return m_running; }

    void start() override { m_running = m_loaded; }
    void stop() override  { m_running = false; ++stops; }
    void feedAudio(const QByteArray& pcm) override { if (m_running) fed << pcm; }

    // What the real engine does when loading finishes.
    void finishLoading() { m_loaded = true; emit modelLoaded(); }

private:
    bool m_loaded  = false;
    bool m_running = false;
};

// Records what reached the focused window, and the text it now holds.
class FakeSink : public TextSink
{
public:
    QStringList ops;
    QString     text;

    void typeText(const QString& t) override
    {
        ops << QStringLiteral("type:") + t;
        text += t;
    }
    // Like a real editor, Backspace deletes a whole user-visible character
    // (grapheme cluster), not one UTF-16 code unit.
    void sendBackspaces(int n) override
    {
        ops << QStringLiteral("bs:%1").arg(n);
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
        finder.toEnd();
        for (int i = 0; i < n && finder.position() > 0; ++i)
            finder.toPreviousBoundary();
        text.truncate(qMax<qsizetype>(finder.position(), 0));
    }
    void moveCursorLeft(int n) override { ops << QStringLiteral("left:%1").arg(n); }
};

using Status = DictationController::Status;

} // namespace

class DictationControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void unavailableUntilModelLoaded();
    void startOpensSourceAndEngine();
    void startFailsWhenMicrophoneCannotOpen();
    void microphoneErrorEndsSession();
    void audioIsFedToEngine();
    void finalIsFormattedAndTyped();
    void commandPlacesCaretAndCannotBeUndone();
    void undoRemovesLastFinal();
    void partialsPreviewedButNotTypedByDefault();
    void livePartialsAreReplacedByFinal();
    void pausedFinalsAreNotTyped();
    void finalFlushedAfterStopIsTyped();
    void finalFlushedAfterPausedStopIsNotTyped();
    void latePartialAfterStopIsIgnored();
    void injectingFallsBackToListening();
    void undoCountsUserVisibleCharacters();
    void livePartialRetractedByUserVisibleCharacters();
    void loadModelEndsSession();
    void modelLoadFailureIsReported();
    void engineErrorIsForwarded();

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

void DictationControllerTest::unavailableUntilModelLoaded()
{
    QCOMPARE(m_ctl->status(), Status::Unavailable);
    QVERIFY(!m_ctl->isReady());

    m_ctl->start();
    QVERIFY(!m_ctl->isDictating());
    QCOMPARE(m_source->starts, 0);

    m_ctl->loadModel(QStringLiteral("model.bin"));
    QCOMPARE(m_engine->loadedPath, QStringLiteral("model.bin"));
    m_engine->finishLoading();
    QVERIFY(m_ctl->isReady());
    QCOMPARE(m_ctl->status(), Status::Ready);
    QCOMPARE(statuses().last(), Status::Ready);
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
    QCOMPARE(m_ctl->status(), Status::Ready);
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
    QVERIFY(statuses().isEmpty());   // still Ready; the error is what shows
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
    QCOMPARE(statuses(), QList<Status>{Status::Ready});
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
    QVERIFY(statuses().isEmpty());   // stays Ready, not "Injecting"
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

    m_ctl->loadModel(QStringLiteral("other.bin"));
    QVERIFY(!m_ctl->isDictating());
    QVERIFY(!m_ctl->isReady());
    QVERIFY(!m_source->isCapturing());
    QCOMPARE(m_engine->stops, 1);   // flushes the open utterance first
    QCOMPARE(statuses(), QList<Status>{Status::Unavailable});

    m_ctl->start();   // not until the new model is in
    QVERIFY(!m_ctl->isDictating());

    m_engine->finishLoading();
    QCOMPARE(m_ctl->status(), Status::Ready);
}

void DictationControllerTest::modelLoadFailureIsReported()
{
    QList<QString> order;   // status changes and errors, in the order emitted
    connect(m_ctl, &DictationController::statusChanged, m_ctl,
            [&](Status s){ order << QString::fromLatin1(QMetaEnum::fromType<Status>().valueToKey(int(s))); });
    connect(m_ctl, &DictationController::errorOccurred, m_ctl,
            [&](const QString& msg){ order << msg; });

    m_ctl->loadModel(QStringLiteral("broken.bin"));
    emit m_engine->modelLoadFailed(QStringLiteral("Failed to load speech model: broken.bin"));
    QCOMPARE(m_ctl->status(), Status::NoModel);
    QVERIFY(!m_ctl->isReady());
    // The error comes last, so it is what the user is left looking at.
    QCOMPARE(order, (QList<QString>{QStringLiteral("Unavailable"), QStringLiteral("NoModel"),
                                   QStringLiteral("Failed to load speech model: broken.bin")}));

    m_ctl->start();
    QVERIFY(!m_ctl->isDictating());

    // Another model can still be loaded afterwards.
    m_ctl->loadModel(QStringLiteral("model.bin"));
    QCOMPARE(m_ctl->status(), Status::Unavailable);
    m_engine->finishLoading();
    QCOMPARE(m_ctl->status(), Status::Ready);
}

void DictationControllerTest::engineErrorIsForwarded()
{
    makeReady();
    QSignalSpy errors(m_ctl, &DictationController::errorOccurred);
    emit m_engine->errorOccurred(QStringLiteral("Speech recognition failed."));
    QCOMPARE(errors.count(), 1);
    QCOMPARE(m_ctl->status(), Status::Ready);   // recognition errors keep the model
}

QTEST_GUILESS_MAIN(DictationControllerTest)
#include "tst_dictationcontroller.moc"
