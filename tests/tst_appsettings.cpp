#include <QtTest>
#include <QSettings>
#include <QTemporaryDir>
#include "appsettings.h"
#include "testmodel.h"
#include "transcriptprocessor.h"

// Unit tests for AppSettings::load/save: the keys must stay the ones existing
// installs already have on disk, missing or bad values fall back to the
// defaults, and everything saved loads back unchanged.
class AppSettingsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void emptyStoreLoadsDefaults();
    void readsTheKeysExistingInstallsUse();
    void saveThenLoadRoundTrips();
    void unversionedEmptyCommandMapLoadsBuiltInCommands();
    void emptiedCommandListStaysEmpty();
    void untouchedOldCommandsGetTheNewOnes();
    void normalizedTidiesTheVocabulary();
    void normalizedInlineCommandsOnlyWithAutoFormat();
    void saveWritesTheStoreVersion();
    void outOfRangeEnumsFallBackToDefaults();
    void windowPositionReadsTheExistingKey();
    void windowPositionMissingLoadsAsNone();
    void windowPositionRoundTripsAndClears();
    void windowStateLeavesPreferencesAlone();
    void storeIsTheFileExistingInstallsUse();
    void normalizedDefaultsAreUnchanged();
    void normalizedClampsOpacity();
    void normalizedFixesMissingModelNameAndLanguages();
    void normalizedKeepsTheUsersModel();
    void normalizedEnglishOnlyModelDecodesEnglish();
    void normalizedPartialsOnlyWhenTyping();
    void normalizedEdgeHideOnlyWhenLocked();
    void rulesForTheSettingsDialog();

private:
    QString storePath() const { return m_path; }
    static void compareAll(const AppSettings& got, const AppSettings& want);

    QTemporaryDir m_dir;
    // Over a folder without models of the user's.
    const ModelCatalog m_models{m_dir.filePath(QStringLiteral("models"))};
    QString       m_path;
    int           m_count = 0;
};

// A new file per test, so no test sees another's values (QSettings caches an
// open file per process, so reusing one path is not a clean slate).
void AppSettingsTest::init()
{
    QVERIFY(m_dir.isValid());
    m_path = m_dir.filePath(QStringLiteral("settings-%1.ini").arg(++m_count));
}

void AppSettingsTest::compareAll(const AppSettings& got, const AppSettings& want)
{
    QCOMPARE(got.windowOpacity,    want.windowOpacity);
    QCOMPARE(got.alwaysOnTop,      want.alwaysOnTop);
    QCOMPARE(got.startMinimized,   want.startMinimized);
    QCOMPARE(got.xMinimizesApp,    want.xMinimizesApp);
    QCOMPARE(got.launchOnStartup,  want.launchOnStartup);
    QCOMPARE(got.audioFeedback,    want.audioFeedback);
    QCOMPARE(got.checkForUpdates, want.checkForUpdates);
    QCOMPARE(got.keepHistory, want.keepHistory);
    QCOMPARE(got.inputDevice,      want.inputDevice);
    QCOMPARE(got.sttModel,         want.sttModel);
    QCOMPARE(got.sttLanguage,      want.sttLanguage);
    QCOMPARE(int(got.injectionMode), int(want.injectionMode));
    QCOMPARE(got.injectPartials,   want.injectPartials);
    QCOMPARE(got.vocabulary,       want.vocabulary);
    QCOMPARE(got.inlineCommands,   want.inlineCommands);
    QCOMPARE(got.autoFormat,       want.autoFormat);
    QCOMPARE(got.hotkey,           want.hotkey);
    QCOMPARE(got.hotkeyPushToTalk, want.hotkeyPushToTalk);
    QVERIFY(got.commands == want.commands);
    QCOMPARE(got.language,         want.language);
    QCOMPARE(int(got.edgeLock),    int(want.edgeLock));
    QCOMPARE(got.edgeHide,         want.edgeHide);
}

void AppSettingsTest::emptyStoreLoadsDefaults()
{
    const QSettings store(storePath(), QSettings::IniFormat);
    const AppSettings s = AppSettings::load(store);
    compareAll(s, AppSettings{});
    QCOMPARE(s.sttModel, QStringLiteral("ggml-base.en.bin"));
    QVERIFY(s.commands == TranscriptProcessor::defaultCommands());
}

// Written the way earlier builds wrote them, key by key.  A renamed key would
// silently reset that preference for every existing user.
void AppSettingsTest::readsTheKeysExistingInstallsUse()
{
    {
        QSettings store(storePath(), QSettings::IniFormat);
        store.setValue("window/opacity",         0.6);
        store.setValue("window/alwaysOnTop",     false);
        store.setValue("window/startMin",        true);
        store.setValue("window/xMinimizesApp",   true);
        store.setValue("window/launchOnStartup", true);
        store.setValue("window/edgeLock",        2);
        store.setValue("window/edgeHide",        true);
        store.setValue("audio/enabled",          true);
        store.setValue("audio/inputDevice",      "abc123");
        store.setValue("stt/model",              "ggml-small.en.bin");
        store.setValue("stt/language",           "auto");
        store.setValue("inject/mode",            1);
        store.setValue("inject/partials",        true);
        store.setValue("inject/autoFormat",      false);
        store.setValue("hotkey/sequence",        "Ctrl+Alt+D");
        store.setValue("hotkey/pushToTalk",      true);
        store.setValue("commands",               QVariantMap{{"comma", ","}});
        store.setValue("language",               "fr");
    }

    const QSettings store(storePath(), QSettings::IniFormat);
    const AppSettings s = AppSettings::load(store);
    QCOMPARE(s.windowOpacity,    0.6);
    QCOMPARE(s.alwaysOnTop,      false);
    QCOMPARE(s.startMinimized,   true);
    QCOMPARE(s.xMinimizesApp,    true);
    QCOMPARE(s.launchOnStartup,  true);
    QCOMPARE(int(s.edgeLock),    int(EdgeLock::Right));
    QCOMPARE(s.edgeHide,         true);
    QCOMPARE(s.audioFeedback,    true);
    QCOMPARE(s.inputDevice,      QStringLiteral("abc123"));
    QCOMPARE(s.sttModel,         QStringLiteral("ggml-small.en.bin"));
    QCOMPARE(s.sttLanguage,      QStringLiteral("auto"));
    QCOMPARE(int(s.injectionMode), int(InjectionMode::ClipboardPaste));
    QCOMPARE(s.injectPartials,   true);
    QCOMPARE(s.autoFormat,       false);
    QCOMPARE(s.hotkey,           QStringLiteral("Ctrl+Alt+D"));
    QCOMPARE(s.hotkeyPushToTalk, true);
    QCOMPARE(s.commands.size(),  1);
    QCOMPARE(s.commands.value("comma"), QStringLiteral(","));
    QCOMPARE(s.language,         QStringLiteral("fr"));
}

void AppSettingsTest::saveThenLoadRoundTrips()
{
    AppSettings want;
    want.windowOpacity    = 0.45;
    want.alwaysOnTop      = false;
    want.startMinimized   = true;
    want.xMinimizesApp    = true;
    want.launchOnStartup  = true;
    want.audioFeedback    = true;
    want.inputDevice      = "deadbeef";
    want.sttModel         = "ggml-base.bin";
    want.sttLanguage      = "de";
    want.injectionMode    = InjectionMode::ClipboardPaste;
    want.injectPartials   = true;
    want.vocabulary       = QStringList{"OptiTrack", "São Paulo"};
    want.inlineCommands   = true;
    want.autoFormat       = false;
    want.hotkey           = "Ctrl+Shift+Space";
    want.hotkeyPushToTalk = true;
    want.commands         = {{"new paragraph", "\n\n"}, {"brackets", "[{|}]"}};
    want.language         = "zh_CN";
    want.edgeLock         = EdgeLock::Left;
    want.edgeHide         = true;

    {
        QSettings store(storePath(), QSettings::IniFormat);
        want.save(store);
    }
    const QSettings store(storePath(), QSettings::IniFormat);
    compareAll(AppSettings::load(store), want);
}

// A file from before store versions: an empty map there cannot be told from
// one never written, so, as those builds did, it loads as the built-in commands.
void AppSettingsTest::unversionedEmptyCommandMapLoadsBuiltInCommands()
{
    {
        QSettings store(storePath(), QSettings::IniFormat);
        store.setValue("commands", QVariantMap{});
    }
    const QSettings store(storePath(), QSettings::IniFormat);
    QVERIFY(AppSettings::load(store).commands == TranscriptProcessor::defaultCommands());
}

// Removing every voice command in Settings is kept across a restart, also
// where the store drops the empty map (the key is then missing).
void AppSettingsTest::emptiedCommandListStaysEmpty()
{
    AppSettings s;
    s.commands.clear();
    {
        QSettings store(storePath(), QSettings::IniFormat);
        s.save(store);
    }
    {
        const QSettings store(storePath(), QSettings::IniFormat);
        QVERIFY(AppSettings::load(store).commands.isEmpty());
    }
    {
        QSettings store(storePath(), QSettings::IniFormat);
        store.remove("commands");
    }
    const QSettings store(storePath(), QSettings::IniFormat);
    QVERIFY(AppSettings::load(store).commands.isEmpty());
}

// A list saved before version 2 with just the built-in commands of then gets
// the ones added since; one the user changed is left alone, and so is one saved
// from version 2 on, where taking the others out was the user's doing.
void AppSettingsTest::untouchedOldCommandsGetTheNewOnes()
{
    const QVariantMap old{{"new line", "\n"}, {"period", "."}, {"brackets", "[{|}]"}};
    QSettings store(storePath(), QSettings::IniFormat);
    store.setValue("settings/version", 1);
    store.setValue("commands", old);
    QVERIFY(AppSettings::load(store).commands == TranscriptProcessor::defaultCommands());

    QVariantMap changed = old;
    changed.remove("period");
    store.setValue("commands", changed);
    QCOMPARE(AppSettings::load(store).commands.size(), 2);

    store.setValue("settings/version", 2);
    store.setValue("commands", old);
    QCOMPARE(AppSettings::load(store).commands.size(), 3);
}

void AppSettingsTest::normalizedTidiesTheVocabulary()
{
    AppSettings s;
    s.vocabulary = QStringList{" Motive ", "", "São  Paulo", "Motive", "  "};
    QCOMPARE(s.normalized(m_models).vocabulary, (QStringList{"Motive", "São Paulo"}));
}

void AppSettingsTest::normalizedInlineCommandsOnlyWithAutoFormat()
{
    AppSettings s;
    s.inlineCommands = true;
    QCOMPARE(s.normalized(m_models).inlineCommands, true);
    s.autoFormat = false;
    QCOMPARE(s.normalized(m_models).inlineCommands, false);
}

void AppSettingsTest::saveWritesTheStoreVersion()
{
    {
        QSettings store(storePath(), QSettings::IniFormat);
        AppSettings{}.save(store);
    }
    const QSettings store(storePath(), QSettings::IniFormat);
    QCOMPARE(store.value("settings/version").toInt(), AppSettings::kStoreVersion);
    QVERIFY(AppSettings::load(store).commands == TranscriptProcessor::defaultCommands());
}

void AppSettingsTest::outOfRangeEnumsFallBackToDefaults()
{
    {
        QSettings store(storePath(), QSettings::IniFormat);
        store.setValue("inject/mode",     7);
        store.setValue("window/edgeLock", -1);
    }
    const QSettings store(storePath(), QSettings::IniFormat);
    const AppSettings s = AppSettings::load(store);
    QCOMPARE(int(s.injectionMode), int(InjectionMode::Type));
    QCOMPARE(int(s.edgeLock),      int(EdgeLock::None));
}

// Written by earlier builds as "window/pos"; it may be negative (a monitor left
// of or above the primary one).
void AppSettingsTest::windowPositionReadsTheExistingKey()
{
    {
        QSettings store(storePath(), QSettings::IniFormat);
        store.setValue("window/pos", QPoint(-1200, 40));
    }
    const QSettings store(storePath(), QSettings::IniFormat);
    const WindowState w = WindowState::load(store);
    QVERIFY(w.position.has_value());
    QCOMPARE(*w.position, QPoint(-1200, 40));
}

void AppSettingsTest::windowPositionMissingLoadsAsNone()
{
    const QSettings store(storePath(), QSettings::IniFormat);
    QVERIFY(!WindowState::load(store).position.has_value());
}

void AppSettingsTest::windowPositionRoundTripsAndClears()
{
    QSettings store(storePath(), QSettings::IniFormat);
    WindowState w;
    w.position = QPoint(310, 75);
    w.save(store);
    QCOMPARE(WindowState::load(store).position, std::optional<QPoint>(QPoint(310, 75)));

    w.position.reset();
    w.save(store);
    QVERIFY(!store.contains("window/pos"));
    QVERIFY(!WindowState::load(store).position.has_value());
}

// Saving the position (on every window move) must not write the preferences,
// and saving the preferences must not touch the position.
void AppSettingsTest::windowStateLeavesPreferencesAlone()
{
    QSettings store(storePath(), QSettings::IniFormat);
    WindowState w;
    w.position = QPoint(5, 6);
    w.save(store);
    QCOMPARE(store.allKeys(), QStringList{QStringLiteral("window/pos")});

    AppSettings{}.save(store);
    QCOMPARE(WindowState::load(store).position, std::optional<QPoint>(QPoint(5, 6)));
}

// openStore() must keep opening the file installs already have.  The app sets
// an organization domain, which a default-constructed QSettings would use on
// macOS instead (a different .plist, so every setting would be lost).
void AppSettingsTest::storeIsTheFileExistingInstallsUse()
{
    QCoreApplication::setOrganizationName(QStringLiteral("TrackType"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("tracktype.app"));
    QCoreApplication::setApplicationName(QStringLiteral("TrackType"));

    const auto store = AppSettings::openStore();
    QCOMPARE(store->fileName(), QSettings("TrackType", "TrackType").fileName());
#ifdef Q_OS_MACOS
    QVERIFY2(store->fileName().endsWith(QLatin1String("/com.tracktype.TrackType.plist")),
             qPrintable(store->fileName()));
#endif
}

void AppSettingsTest::normalizedDefaultsAreUnchanged()
{
    const AppSettings defaults;
    compareAll(defaults.normalized(m_models), defaults);
    QCOMPARE(defaults.normalized(m_models).language, defaults.language);
}

void AppSettingsTest::normalizedClampsOpacity()
{
    AppSettings s;
    s.windowOpacity = 0.0;   // e.g. a hand-edited file
    QCOMPARE(s.normalized(m_models).windowOpacity, AppSettings::kMinOpacity);
    s.windowOpacity = 3.0;
    QCOMPARE(s.normalized(m_models).windowOpacity, 1.0);
    s.windowOpacity = 0.5;
    QCOMPARE(s.normalized(m_models).windowOpacity, 0.5);
}

void AppSettingsTest::normalizedFixesMissingModelNameAndLanguages()
{
    AppSettings s;
    s.sttModel = "";
    s.language = "xx";
    QCOMPARE(s.normalized(m_models).sttModel, ModelCatalog::defaultModelName());
    QCOMPARE(s.normalized(m_models).language, QStringLiteral("en"));

    s.sttModel    = "ggml-base.bin";   // multilingual
    s.sttLanguage = "not-a-language";
    QCOMPARE(s.normalized(m_models).sttLanguage, QStringLiteral("en"));
    s.sttLanguage = "auto";
    QCOMPARE(s.normalized(m_models).sttLanguage, QStringLiteral("auto"));
    s.sttLanguage = "fr";
    QCOMPARE(s.normalized(m_models).sttLanguage, QStringLiteral("fr"));
    s.language = "fr";
    QCOMPARE(s.normalized(m_models).language, QStringLiteral("fr"));
}

// A model the user added is kept, and its speech language with it if it is
// multilingual, also while its file is missing.
void AppSettingsTest::normalizedKeepsTheUsersModel()
{
    QTemporaryDir models;
    const ModelCatalog catalog(models.path());
    QFile file(models.filePath(QStringLiteral("mine.bin")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(TestModel::multilingual());
    file.close();

    AppSettings s;
    s.sttModel    = "mine.bin";
    s.sttLanguage = "fr";
    QCOMPARE(s.normalized(catalog).sttModel, QStringLiteral("mine.bin"));
    QCOMPARE(s.normalized(catalog).sttLanguage, QStringLiteral("fr"));

    QVERIFY(file.remove());
    QCOMPARE(s.normalized(catalog).sttModel, QStringLiteral("mine.bin"));   // it may come back
    QCOMPARE(s.normalized(catalog).sttLanguage, QStringLiteral("fr"));
}

void AppSettingsTest::normalizedEnglishOnlyModelDecodesEnglish()
{
    AppSettings s;
    s.sttModel    = "ggml-small.en.bin";
    s.sttLanguage = "fr";
    QCOMPARE(s.normalized(m_models).sttLanguage, QStringLiteral("en"));
}

void AppSettingsTest::normalizedPartialsOnlyWhenTyping()
{
    AppSettings s;
    s.injectPartials = true;
    QCOMPARE(s.normalized(m_models).injectPartials, true);
    s.injectionMode = InjectionMode::ClipboardPaste;
    QCOMPARE(s.normalized(m_models).injectPartials, false);
}

void AppSettingsTest::normalizedEdgeHideOnlyWhenLocked()
{
    AppSettings s;
    s.edgeHide = true;
    QCOMPARE(s.normalized(m_models).edgeHide, false);
    s.edgeLock = EdgeLock::Right;
    QCOMPARE(s.normalized(m_models).edgeHide, true);
}

void AppSettingsTest::rulesForTheSettingsDialog()
{
    QVERIFY(AppSettings::speechLanguageSelectable(m_models, QStringLiteral("ggml-base.bin")));
    QVERIFY(!AppSettings::speechLanguageSelectable(m_models, QStringLiteral("ggml-base.en.bin")));
    QVERIFY(AppSettings::speechLanguageSelectable(m_models, QStringLiteral("unknown")));   // it may be
    QVERIFY(AppSettings::partialsAvailable(InjectionMode::Type));
    QVERIFY(!AppSettings::partialsAvailable(InjectionMode::ClipboardPaste));
    QVERIFY(AppSettings::edgeHideAvailable(EdgeLock::Left));
    QVERIFY(!AppSettings::edgeHideAvailable(EdgeLock::None));
}

QTEST_MAIN(AppSettingsTest)
#include "tst_appsettings.moc"
