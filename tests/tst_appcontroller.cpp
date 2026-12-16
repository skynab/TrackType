#include <QtTest>
#include <QFile>
#include <QTemporaryDir>

#include "appcontroller.h"
#include "fakes.h"
#include "modelprovisioner.h"

// AppController with fakes for the microphone, the recognizer and the focused
// window, and a real ModelProvisioner over a folder that already holds the
// model files (so nothing is downloaded).
class AppControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void settingsAreNormalizedAndHandedOn();
    void startLoadsTheChosenModel();
    void applyHandsOnOnlyWhatChanged();
    void newModelIsLoadedAtOnce();
    void hotkeyPressToggles();
    void hotkeyPushToTalkHoldsToDictate();
    void hotkeyIgnoredUntilReady();
    void cueOnlyWhenEnabledAndItHappened();
    void modelMissingAfterLoadFailure();

private:
    // A controller over the fakes with `settings`, started and its model loaded.
    void makeReady(const AppSettings& settings = AppSettings{});
    QString modelPath(const QString& name) const { return m_dir.filePath(name); }

    QTemporaryDir     m_dir;
    FakeSource*       m_source = nullptr;
    FakeEngine*       m_engine = nullptr;
    FakeSink*         m_sink   = nullptr;
    ModelProvisioner* m_models = nullptr;
    AppController*    m_app    = nullptr;
};

void AppControllerTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
    // Stand-ins for downloaded models: the provisioner only checks they exist.
    for (const ModelInfo& m : ModelManager::catalog()) {
        QFile f(modelPath(m.name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("model");
    }
}

void AppControllerTest::init()
{
    m_source = new FakeSource;
    m_engine = new FakeEngine;
    m_sink   = new FakeSink;
    m_models = new ModelProvisioner(m_dir.path());
}

void AppControllerTest::cleanup()
{
    delete m_app;
    m_app = nullptr;
    delete m_models;
    delete m_sink;
    delete m_engine;
    delete m_source;
}

void AppControllerTest::makeReady(const AppSettings& settings)
{
    m_app = new AppController(m_source, m_engine, m_sink, m_models, settings);
    m_app->start();
    m_engine->finishLoading();
    QVERIFY(m_app->dictation()->isReady());
}

void AppControllerTest::settingsAreNormalizedAndHandedOn()
{
    AppSettings s;
    s.inputDevice    = "mic-2";
    s.sttModel       = "ggml-base.bin";   // multilingual
    s.sttLanguage    = "fr";
    s.injectionMode  = InjectionMode::ClipboardPaste;
    s.injectPartials = true;              // cannot be retracted when pasting
    s.windowOpacity  = 0.0;

    m_app = new AppController(m_source, m_engine, m_sink, m_models, s);
    QCOMPARE(m_app->settings().injectPartials, false);
    QCOMPARE(m_app->settings().windowOpacity, AppSettings::kMinOpacity);
    QCOMPARE(m_source->device, QStringLiteral("mic-2"));
    QCOMPARE(m_engine->languages, QStringList{"fr"});
    QCOMPARE(int(m_sink->mode), int(InjectionMode::ClipboardPaste));
    QCOMPARE(m_engine->loads, 0);   // the model waits for start()
}

void AppControllerTest::startLoadsTheChosenModel()
{
    m_app = new AppController(m_source, m_engine, m_sink, m_models, AppSettings{});
    QSignalSpy loading(m_app, &AppController::modelLoading);
    QSignalSpy download(m_app, &AppController::modelDownloadStarted);

    m_app->start();
    QCOMPARE(loading.count(), 1);
    QCOMPARE(download.count(), 0);   // already on disk
    QCOMPARE(m_engine->loadedPath, modelPath(ModelManager::defaultModelName()));
    QVERIFY(!m_app->dictation()->isReady());

    m_engine->finishLoading();
    QVERIFY(m_app->dictation()->isReady());
}

void AppControllerTest::applyHandsOnOnlyWhatChanged()
{
    AppSettings s;
    s.sttModel = "ggml-base.bin";
    makeReady(s);
    m_source->device = "untouched";
    const int loads = m_engine->loads;

    m_app->applySettings(s);   // nothing changed
    QCOMPARE(m_source->device, QStringLiteral("untouched"));
    QCOMPARE(m_engine->languages.size(), 1);
    QCOMPARE(m_engine->loads, loads);
    QVERIFY(m_app->dictation()->isReady());

    s.sttLanguage = "de";
    s.inputDevice = "usb-mic";
    s.injectionMode = InjectionMode::ClipboardPaste;
    m_app->applySettings(s);
    QCOMPARE(m_engine->languages.last(), QStringLiteral("de"));
    QCOMPARE(m_source->device, QStringLiteral("usb-mic"));
    QCOMPARE(int(m_sink->mode), int(InjectionMode::ClipboardPaste));
    QCOMPARE(m_engine->loads, loads);   // same model: not reloaded
}

void AppControllerTest::newModelIsLoadedAtOnce()
{
    makeReady();
    m_app->setDictating(true);
    QVERIFY(m_app->dictation()->isDictating());

    AppSettings s = m_app->settings();
    s.sttModel = "ggml-tiny.en.bin";
    m_app->applySettings(s);
    QCOMPARE(m_engine->loadedPath, modelPath("ggml-tiny.en.bin"));
    QVERIFY(!m_app->dictation()->isDictating());   // the session ends for the switch
    QVERIFY(!m_app->dictation()->isReady());
}

void AppControllerTest::hotkeyPressToggles()
{
    makeReady();
    m_app->hotkeyPressed();
    QVERIFY(m_app->dictation()->isDictating());
    m_app->hotkeyReleased();   // toggle ignores release
    QVERIFY(m_app->dictation()->isDictating());
    m_app->hotkeyPressed();
    QVERIFY(!m_app->dictation()->isDictating());
}

void AppControllerTest::hotkeyPushToTalkHoldsToDictate()
{
    AppSettings s;
    s.hotkeyPushToTalk = true;
    makeReady(s);
    m_app->hotkeyPressed();
    QVERIFY(m_app->dictation()->isDictating());
    m_app->hotkeyPressed();    // e.g. key repeat: still dictating
    QVERIFY(m_app->dictation()->isDictating());
    m_app->hotkeyReleased();
    QVERIFY(!m_app->dictation()->isDictating());
}

void AppControllerTest::hotkeyIgnoredUntilReady()
{
    m_app = new AppController(m_source, m_engine, m_sink, m_models, AppSettings{});
    m_app->start();   // loading, not loaded
    m_app->hotkeyPressed();
    QVERIFY(!m_app->dictation()->isDictating());
    QCOMPARE(m_source->starts, 0);
}

void AppControllerTest::cueOnlyWhenEnabledAndItHappened()
{
    makeReady();   // audio feedback off by default
    QSignalSpy cue(m_app, &AppController::cue);
    m_app->setDictating(true);
    m_app->setDictating(false);
    QCOMPARE(cue.count(), 0);

    AppSettings s = m_app->settings();
    s.audioFeedback = true;
    m_app->applySettings(s);
    m_app->setDictating(true);
    m_app->setDictating(true);    // already on: nothing happens, no cue
    m_app->setDictating(false);
    QCOMPARE(cue.count(), 2);

    m_source->failToOpen = true;  // start fails: no cue
    m_app->setDictating(true);
    QVERIFY(!m_app->dictation()->isDictating());
    QCOMPARE(cue.count(), 2);
}

void AppControllerTest::modelMissingAfterLoadFailure()
{
    m_app = new AppController(m_source, m_engine, m_sink, m_models, AppSettings{});
    m_app->start();
    QVERIFY(!m_app->modelMissing());   // loading

    emit m_engine->modelLoadFailed(QStringLiteral("Failed to load speech model: x"));
    QVERIFY(m_app->modelMissing());

    AppSettings s = m_app->settings();
    s.sttModel = "ggml-tiny.en.bin";
    m_app->applySettings(s);
    QVERIFY(!m_app->modelMissing());   // another one is loading
    m_engine->finishLoading();
    QVERIFY(m_app->dictation()->isReady());
}

QTEST_GUILESS_MAIN(AppControllerTest)
#include "tst_appcontroller.moc"
