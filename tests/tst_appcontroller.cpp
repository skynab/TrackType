#include <QtTest>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QUrl>

#include <memory>
#include <optional>

#include "appcontroller.h"
#include "fakes.h"
#include "testmodel.h"
#include "modelprovisioner.h"

// AppController with fakes for the microphone, the recognizer and the focused
// window, a real ModelProvisioner over a folder that already holds the model
// files, and a new settings file for each test.  The provisioner's catalog is
// the real one with stand-in files: each model is the 5 bytes "model", and
// downloads come from a local copy (file://), so nothing touches the network.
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
    void statusFollowsTheModelThenTheSession();
    void noModelAfterLoadFailure();
    void downloadShowsOverALoadedModel();
    void failedStartIsReportedWithItsError();
    void typingProblemStopsTheStartAndShows();
    void errorLastsUntilTheStatusChanges();
    void damagedModelFileCanBeDownloadedAgain();
    void loadFailureIsAModelFailure();
    void sessionControlsGoThroughTheController();
    void microphoneLevelAndListPassThrough();
    void settingsAreLoadedFromTheStore();
    void applySavesAndReportsTheSettings();
    void windowStateIsSavedApart();
    void missingModelKeepsTheChoice();

private:
    // A controller over the fakes, with `settings` saved in its settings file.
    void makeController(const AppSettings& settings = AppSettings{});
    // The same, started and its model loaded.
    void makeReady(const AppSettings& settings = AppSettings{});
    QString modelPath(const QString& name) const { return m_dir.filePath(name); }
    // `m` from the catalog, describing the stand-in.
    ModelInfo standIn(ModelInfo m) const;

    QTemporaryDir     m_dir;
    // A new file per test: QSettings caches an open file per process, so
    // reusing one path is not a clean slate.
    std::unique_ptr<QSettings> m_store;
    int               m_storeCount = 0;
    FakeSource*       m_source = nullptr;
    FakeEngine*       m_engine = nullptr;
    FakeSink*         m_sink   = nullptr;
    std::optional<ModelCatalog> m_catalog;   // the real one, of stand-ins
    ModelProvisioner* m_models = nullptr;
    AppController*    m_app    = nullptr;
};

void AppControllerTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
    // Stand-ins for downloaded models, and the "remote" copies to download.
    QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("remote")));
    for (const ModelInfo& m : ModelCatalog::builtIn()) {
        for (const QString& path : {modelPath(m.name), m_dir.filePath("remote/" + m.name)}) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("model");
        }
    }
    QList<ModelInfo> offered;
    for (const ModelInfo& m : ModelCatalog::builtIn())
        offered << standIn(m);
    m_catalog.emplace(m_dir.path(), offered);
}

ModelInfo AppControllerTest::standIn(ModelInfo m) const
{
    m.url    = QUrl::fromLocalFile(m_dir.filePath("remote/" + m.name)).toString();
    m.sha256 = QString::fromLatin1(
        QCryptographicHash::hash("model", QCryptographicHash::Sha256).toHex());
    m.size   = 5;
    return m;
}

void AppControllerTest::init()
{
    m_source = new FakeSource;
    m_engine = new FakeEngine;
    m_sink   = new FakeSink;
    m_models = new ModelProvisioner(m_dir.path());
    m_store  = std::make_unique<QSettings>(
        m_dir.filePath(QStringLiteral("settings-%1.ini").arg(++m_storeCount)),
        QSettings::IniFormat);
}

void AppControllerTest::cleanup()
{
    delete m_app;
    m_app = nullptr;
    delete m_models;
    delete m_sink;
    delete m_engine;
    delete m_source;
    m_store.reset();
}

void AppControllerTest::makeController(const AppSettings& settings)
{
    settings.save(*m_store);
    m_app = new AppController(m_source, m_engine, m_sink, m_models, &*m_catalog, m_store.get());
}

void AppControllerTest::makeReady(const AppSettings& settings)
{
    makeController(settings);
    m_app->start();
    m_engine->finishLoading();
    QVERIFY(m_app->isReady());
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

    makeController(s);
    QCOMPARE(m_app->settings().injectPartials, false);
    QCOMPARE(m_app->settings().windowOpacity, AppSettings::kMinOpacity);
    QCOMPARE(m_source->device, QStringLiteral("mic-2"));
    QCOMPARE(m_engine->languages, QStringList{"fr"});
    QCOMPARE(int(m_sink->mode), int(InjectionMode::ClipboardPaste));
    QCOMPARE(m_engine->loads, 0);   // the model waits for start()
}

void AppControllerTest::startLoadsTheChosenModel()
{
    makeController();
    QSignalSpy loading(m_app, &AppController::modelLoading);
    QSignalSpy download(m_app, &AppController::modelDownloadStarted);

    m_app->start();
    QCOMPARE(loading.count(), 1);
    QCOMPARE(download.count(), 0);   // already on disk
    QCOMPARE(m_engine->loadedPath, modelPath(ModelCatalog::defaultModelName()));
    QVERIFY(!m_app->isReady());

    m_engine->finishLoading();
    QVERIFY(m_app->isReady());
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
    QCOMPARE(m_engine->vocabularies.size(), 1);
    QCOMPARE(m_engine->loads, loads);
    QVERIFY(m_app->isReady());

    s.sttLanguage = "de";
    s.vocabulary = QStringList{"Motive"};
    s.inputDevice = "usb-mic";
    s.injectionMode = InjectionMode::ClipboardPaste;
    m_app->applySettings(s);
    QCOMPARE(m_engine->languages.last(), QStringLiteral("de"));
    QCOMPARE(m_engine->vocabularies.last(), QStringList{"Motive"});
    QCOMPARE(m_source->device, QStringLiteral("usb-mic"));
    QCOMPARE(int(m_sink->mode), int(InjectionMode::ClipboardPaste));
    QCOMPARE(m_engine->loads, loads);   // same model: not reloaded
}

void AppControllerTest::newModelIsLoadedAtOnce()
{
    makeReady();
    m_app->setDictating(true);
    QVERIFY(m_app->isDictating());

    AppSettings s = m_app->settings();
    s.sttModel = "ggml-tiny.en.bin";
    m_app->applySettings(s);
    QCOMPARE(m_engine->loadedPath, modelPath("ggml-tiny.en.bin"));
    QVERIFY(!m_app->isDictating());   // the session ends for the switch
    QVERIFY(!m_app->isReady());
}

void AppControllerTest::hotkeyPressToggles()
{
    makeReady();
    m_app->hotkeyPressed();
    QVERIFY(m_app->isDictating());
    m_app->hotkeyReleased();   // toggle ignores release
    QVERIFY(m_app->isDictating());
    m_app->hotkeyPressed();
    QVERIFY(!m_app->isDictating());
}

void AppControllerTest::hotkeyPushToTalkHoldsToDictate()
{
    AppSettings s;
    s.hotkeyPushToTalk = true;
    makeReady(s);
    m_app->hotkeyPressed();
    QVERIFY(m_app->isDictating());
    m_app->hotkeyPressed();    // e.g. key repeat: still dictating
    QVERIFY(m_app->isDictating());
    m_app->hotkeyReleased();
    QVERIFY(!m_app->isDictating());
}

void AppControllerTest::hotkeyIgnoredUntilReady()
{
    makeController();
    m_app->start();   // loading, not loaded
    m_app->hotkeyPressed();
    QVERIFY(!m_app->isDictating());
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
    QVERIFY(!m_app->isDictating());
    QCOMPARE(cue.count(), 2);
}

void AppControllerTest::statusFollowsTheModelThenTheSession()
{
    using Status = AppController::Status;
    makeController();
    QSignalSpy changed(m_app, &AppController::stateChanged);
    QCOMPARE(m_app->status(), Status::Starting);

    m_app->start();                       // on disk: straight to loading
    QCOMPARE(m_app->status(), Status::Loading);
    m_engine->finishLoading();
    QCOMPARE(m_app->status(), Status::Ready);

    m_app->setDictating(true);
    QCOMPARE(m_app->status(), Status::Listening);
    m_app->togglePause();
    QCOMPARE(m_app->status(), Status::Paused);
    m_app->setDictating(false);
    QCOMPARE(m_app->status(), Status::Ready);
    QVERIFY(changed.count() >= 5);        // every step was announced
}

void AppControllerTest::noModelAfterLoadFailure()
{
    using Status = AppController::Status;
    makeController();
    m_app->start();
    emit m_engine->modelLoadFailed(QStringLiteral("Failed to load speech model: x"));
    QCOMPARE(m_app->status(), Status::NoModel);
    QCOMPARE(m_app->error(), QStringLiteral("Failed to load speech model: x"));

    AppSettings s = m_app->settings();
    s.sttModel = "ggml-tiny.en.bin";
    m_app->applySettings(s);
    QCOMPARE(m_app->status(), Status::Loading);   // another one is on its way
    QVERIFY(m_app->error().isEmpty());
    m_engine->finishLoading();
    QCOMPARE(m_app->status(), Status::Ready);
}

void AppControllerTest::downloadShowsOverALoadedModel()
{
    using Status = AppController::Status;
    makeController();
    emit m_models->downloadStarted(QStringLiteral("ggml-base.en.bin"));
    QCOMPARE(m_app->status(), Status::Downloading);
    emit m_models->failed(QStringLiteral("offline"));
    QCOMPARE(m_app->status(), Status::NoModel);   // nothing loaded: cannot dictate

    m_app->start();
    m_engine->finishLoading();
    QCOMPARE(m_app->status(), Status::Ready);
    emit m_models->downloadStarted(QStringLiteral("ggml-small.en.bin"));
    QCOMPARE(m_app->status(), Status::Downloading);
    m_app->setDictating(true);                    // the loaded model still dictates
    QCOMPARE(m_app->status(), Status::Listening);
    m_app->setDictating(false);
    emit m_models->failed(QStringLiteral("offline"));
    QCOMPARE(m_app->status(), Status::Ready);     // the old model is still there
}

void AppControllerTest::failedStartIsReportedWithItsError()
{
    makeReady();
    m_source->failToOpen = true;
    QSignalSpy changed(m_app, &AppController::stateChanged);
    QSignalSpy errors(m_app, &AppController::errorOccurred);

    m_app->setDictating(true);
    QVERIFY(!m_app->isDictating());
    QCOMPARE(m_app->status(), AppController::Status::Ready);
    QCOMPARE(m_app->error(), QStringLiteral("No microphone found."));
    QCOMPARE(errors.count(), 1);
    // After the error, so a window that showed "dictating" shows it did not.
    QVERIFY(changed.count() >= 2);
}

void AppControllerTest::typingProblemStopsTheStartAndShows()
{
    AppSettings s;
    s.audioFeedback = true;
    makeReady(s);
    QSignalSpy errors(m_app, &AppController::errorOccurred);
    QSignalSpy cues(m_app, &AppController::cue);
    QVERIFY(m_app->typingProblem().isEmpty());

    m_sink->problem = QStringLiteral("No permission.");
    QCOMPARE(m_app->typingProblem(), QStringLiteral("No permission."));
    m_app->hotkeyPressed();
    QVERIFY(!m_app->isDictating());
    QCOMPARE(m_app->error(), QStringLiteral("No permission."));
    QCOMPARE(errors.count(), 1);
    QCOMPARE(cues.count(), 0);
}

void AppControllerTest::errorLastsUntilTheStatusChanges()
{
    makeReady();
    m_app->setDictating(true);
    emit m_engine->finalTranscript(QStringLiteral("hello"));
    QTRY_COMPARE(m_app->status(), AppController::Status::Listening);   // after Injecting
    QVERIFY(m_app->canUndo());

    emit m_engine->errorOccurred(QStringLiteral("Speech recognition failed."));
    QCOMPARE(m_app->error(), QStringLiteral("Speech recognition failed."));

    QSignalSpy changed(m_app, &AppController::stateChanged);
    m_app->undoLastInjection();                  // stateChanged(), not a status change
    QCOMPARE(changed.count(), 1);
    QCOMPARE(m_app->error(), QStringLiteral("Speech recognition failed."));

    m_app->setDictating(false);                  // Ready: the status moved on
    QVERIFY(m_app->error().isEmpty());
    m_app->setDictating(true);
    QVERIFY(m_app->error().isEmpty());
}

void AppControllerTest::damagedModelFileCanBeDownloadedAgain()
{
    using Status = AppController::Status;
    const QString path = modelPath(QStringLiteral("ggml-tiny.en.bin"));
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("mod");                            // truncated
    }
    AppSettings s;
    s.sttModel = QStringLiteral("ggml-tiny.en.bin");
    makeController(s);
    QSignalSpy failed(m_app, &AppController::modelFailed);

    m_app->start();
    QCOMPARE(failed.count(), 1);
    QCOMPARE(m_app->status(), Status::NoModel);
    QCOMPARE(m_engine->loads, 0);                  // never handed to the recognizer

    m_app->downloadModelAgain();
    QCOMPARE(m_app->status(), Status::Downloading);
    QTRY_COMPARE(m_app->status(), Status::Loading);
    QCOMPARE(m_engine->loadedPath, path);
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), QByteArray("model"));    // replaced by the verified copy
    m_engine->finishLoading();
    QCOMPARE(m_app->status(), Status::Ready);
}

void AppControllerTest::loadFailureIsAModelFailure()
{
    using Status = AppController::Status;
    makeController();
    QSignalSpy failed(m_app, &AppController::modelFailed);
    QSignalSpy errors(m_app, &AppController::errorOccurred);
    m_app->start();

    emit m_engine->modelLoadFailed(QStringLiteral("Failed to load speech model: x"));
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.first().first().toString(), QStringLiteral("Failed to load speech model: x"));
    QCOMPARE(errors.count(), 0);                   // one report, not two
    QCOMPARE(m_app->status(), Status::NoModel);
    QCOMPARE(m_app->error(), QStringLiteral("Failed to load speech model: x"));

    const int loads = m_engine->loads;
    m_app->downloadModelAgain();                   // even though the file is there
    QCOMPARE(m_app->status(), Status::Downloading);
    QTRY_COMPARE(m_engine->loads, loads + 1);
    QCOMPARE(m_app->status(), Status::Loading);
}

void AppControllerTest::sessionControlsGoThroughTheController()
{
    makeReady();
    QSignalSpy changed(m_app, &AppController::stateChanged);
    QSignalSpy preview(m_app, &AppController::previewChanged);

    m_app->togglePause();                        // not dictating: nothing to pause
    QVERIFY(!m_app->isPaused());

    m_app->setDictating(true);
    emit m_engine->partialTranscript(QStringLiteral("hel"));
    QVERIFY(!preview.isEmpty());
    QVERIFY(!preview.last().first().toString().isEmpty());

    m_app->togglePause();
    QVERIFY(m_app->isPaused());
    QCOMPARE(m_app->status(), AppController::Status::Paused);
    QVERIFY(preview.last().first().toString().isEmpty());   // paused: preview hidden
    m_app->togglePause();
    QVERIFY(!m_app->isPaused());

    emit m_engine->finalTranscript(QStringLiteral("hello"));
    QVERIFY(m_app->canUndo());
    QVERIFY(!m_sink->text.isEmpty());
    m_app->undoLastInjection();
    QVERIFY(!m_app->canUndo());
    QVERIFY(m_sink->text.isEmpty());
    QVERIFY(changed.count() >= 5);               // each step was announced
}

void AppControllerTest::microphoneLevelAndListPassThrough()
{
    makeController();
    QSignalSpy level(m_app, &AppController::inputLevelChanged);
    emit m_source->levelChanged(0.25);
    QCOMPARE(level.count(), 1);
    QCOMPARE(level.first().first().toReal(), 0.25);

    m_source->devices = {{QStringLiteral("usb"), QStringLiteral("USB Mic"), true}};
    const QList<AudioInputDevice> listed = m_app->inputDevices();
    QCOMPARE(listed.size(), 1);
    QCOMPARE(listed.first().id, QStringLiteral("usb"));
}

void AppControllerTest::settingsAreLoadedFromTheStore()
{
    m_store->setValue("stt/language", "de");
    m_store->setValue("window/opacity", 5.0);   // out of range
    m_app = new AppController(m_source, m_engine, m_sink, m_models, &*m_catalog, m_store.get());
    // English-only default model: decodes English whatever was stored.
    QCOMPARE(m_app->settings().sttLanguage, QStringLiteral("en"));
    QCOMPARE(m_app->settings().windowOpacity, 1.0);
}

void AppControllerTest::applySavesAndReportsTheSettings()
{
    makeReady();
    QList<AppSettings> reported;
    connect(m_app, &AppController::settingsApplied,
            this, [&](const AppSettings& previous){
        reported << previous;
        // Saved before anyone hears of it.
        QCOMPARE(AppSettings::load(*m_store).hotkey, m_app->settings().hotkey);
    });

    AppSettings s = m_app->settings();
    s.hotkey         = "Ctrl+Alt+D";
    s.windowOpacity  = 0.0;                          // saved normalized
    s.injectionMode  = InjectionMode::ClipboardPaste;
    s.injectPartials = true;
    m_app->applySettings(s);

    QCOMPARE(reported.size(), 1);
    QCOMPARE(reported[0].hotkey, QString());         // what was in use before
    const AppSettings saved = AppSettings::load(*m_store);
    QCOMPARE(saved.hotkey, QStringLiteral("Ctrl+Alt+D"));
    QCOMPARE(saved.windowOpacity, AppSettings::kMinOpacity);
    QCOMPARE(saved.injectPartials, false);

    m_app->applySettings(m_app->settings());   // nothing changed: still reported
    QCOMPARE(reported.size(), 2);
}

void AppControllerTest::windowStateIsSavedApart()
{
    makeController();
    QVERIFY(!m_app->windowState().position.has_value());
    const QStringList before = m_store->allKeys();

    WindowState w;
    w.position = QPoint(310, 75);
    m_app->saveWindowState(w);
    QCOMPARE(m_app->windowState().position, std::optional<QPoint>(QPoint(310, 75)));
    // Only the position is written: no preference is saved with it.
    QCOMPARE(m_store->allKeys().size(), before.size() + 1);
}

// The user's own model is gone for a while: the default stands in, saving other
// settings keeps the choice, and it is used again once the file is back.
void AppControllerTest::missingModelKeepsTheChoice()
{
    AppSettings s;
    s.sttModel    = QStringLiteral("mine.bin");
    s.sttLanguage = QStringLiteral("fr");
    makeReady(s);
    QCOMPARE(m_engine->loadedPath, modelPath(ModelCatalog::defaultModelName()));
    QCOMPARE(m_engine->languages, QStringList{QStringLiteral("en")});   // what that one decodes
    QVERIFY(m_app->canDownloadModel());

    const int loads = m_engine->loads;
    s = m_app->settings();
    s.alwaysOnTop = !s.alwaysOnTop;
    m_app->applySettings(s);
    QCOMPARE(m_engine->loads, loads);
    AppSettings saved = AppSettings::load(*m_store);
    QCOMPARE(saved.sttModel, QStringLiteral("mine.bin"));
    QCOMPARE(saved.sttLanguage, QStringLiteral("fr"));

    QFile file(modelPath(s.sttModel));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(TestModel::multilingual());
    file.close();
    const auto remove = qScopeGuard([&]{ file.remove(); });
    m_app->applySettings(m_app->settings());
    QCOMPARE(m_engine->loadedPath, modelPath(s.sttModel));
    QCOMPARE(m_engine->languages.last(), QStringLiteral("fr"));
    QVERIFY(!m_app->canDownloadModel());
}

QTEST_GUILESS_MAIN(AppControllerTest)
#include "tst_appcontroller.moc"
