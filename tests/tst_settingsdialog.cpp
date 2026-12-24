#include <QtTest>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>

#include "modelcatalog.h"
#include "settingsdialog.h"
#include "testmodel.h"
#include "uilanguage.h"

// The Settings dialog, on the offscreen platform (see main()): every setting
// shown and read back unchanged, Reset and Cancel, the controls AppSettings'
// rules disable, and no control left without text.

namespace {

// No translations: English, the source language.
std::unique_ptr<QTranslator> noTranslator(const QString&) { return nullptr; }

// The microphones every dialog here offers, whatever the machine has.
QList<AudioInputDevice> microphones()
{
    return {
        {QStringLiteral("built-in"), QStringLiteral("Built-in Microphone"), true},
        {QStringLiteral("usb"),      QStringLiteral("USB Headset"),         false},
    };
}

// Nothing stands in the way of typing into other apps.
QString canType() { return {}; }

// Where the user would allow it, on an OS that asks.
const QUrl kPermissionPage(QStringLiteral("test-settings:typing"));

// Every preference changed from its default, and still valid (normalized), but
// for the injection mode: pasting rules out partial results.
AppSettings everythingChanged()
{
    AppSettings s;
    s.windowOpacity    = 0.55;
    s.alwaysOnTop      = false;
    s.startMinimized   = true;
    s.xMinimizesApp    = true;
    s.launchOnStartup  = true;
    s.audioFeedback    = true;
    s.checkForUpdates  = false;
    s.keepHistory      = true;
    s.inputDevice      = QStringLiteral("usb");
    s.sttModel         = QStringLiteral("ggml-base.bin");   // multilingual
    s.sttLanguage      = QStringLiteral("fr");
    s.vocabulary       = QStringList{QStringLiteral("OptiTrack"), QStringLiteral("São Paulo")};
    s.injectionMode    = InjectionMode::Type;
    s.injectPartials   = true;
    s.autoFormat       = false;
    s.hotkey           = QStringLiteral("Ctrl+Alt+D");
    s.hotkeyPushToTalk = true;
    s.commands         = {{QStringLiteral("smiley"), QStringLiteral(":)")}};
    s.language         = QStringLiteral("fr");
    s.edgeLock         = EdgeLock::Right;
    s.edgeHide         = true;
    return s;
}

// The choices everythingChanged() leaves out.
AppSettings otherChoices()
{
    AppSettings s = everythingChanged();
    s.sttModel       = QStringLiteral("ggml-tiny.en.bin");   // English-only
    s.sttLanguage    = QStringLiteral("en");
    s.injectionMode  = InjectionMode::ClipboardPaste;
    s.injectPartials = false;
    s.edgeLock       = EdgeLock::Left;
    s.autoFormat     = true;
    s.inlineCommands = true;
    s.edgeHide       = false;
    s.windowOpacity  = AppSettings::kMinOpacity;
    return s;
}

// Every preference as it is stored, "key = value" (AppSettings::save writes
// them all), so that comparing two needs no list of its own to keep up.
QStringList stored(const AppSettings& s)
{
    QTemporaryDir dir;
    QSettings store(dir.filePath(QStringLiteral("s.ini")), QSettings::IniFormat);
    s.save(store);
    QStringList out;
    for (const QString& key : store.allKeys())
        out << key + QStringLiteral(" = ") + QDebug::toString(store.value(key));
    return out;
}

void compareAll(const AppSettings& got, const AppSettings& want)
{
    QCOMPARE(stored(got), stored(want));
}

QPushButton* button(SettingsDialog& dlg, QDialogButtonBox::ButtonRole role)
{
    const auto* box = dlg.findChild<QDialogButtonBox*>();
    for (QAbstractButton* b : box->buttons())
        if (box->buttonRole(b) == role)
            return qobject_cast<QPushButton*>(b);
    return nullptr;
}

void selectData(QComboBox* combo, const QVariant& data)
{
    combo->setCurrentIndex(combo->findData(data));
}

} // namespace

class SettingsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_language = std::make_unique<UiLanguage>(qApp, &noTranslator); }
    void cleanup() { m_language.reset(); }

    void everyPreferenceIsCovered();
    void settingsRoundTrip_data();
    void settingsRoundTrip();
    void resetShowsTheDefaults_data();
    void resetShowsTheDefaults();
    void controlsTheRulesResetAreBoundToo();
    void cancelKeepsTheSettings();
    void rulesDisableWhatTheyWouldUndo();
    void startMinimizedIsShown();
    void microphonesAreListed();
    void theUsersModelsAreListed();
    void typingProblemShowsUntilItIsFixed();
    void permissionPageIsOpenedWhereThereIsOne();
    void everyControlHasText();

private:
    // Open a dialog on `s`, press the button with `role`, return what it holds.
    AppSettings press(const AppSettings& s, QDialogButtonBox::ButtonRole role);

    // Over a folder without models of the user's.
    QTemporaryDir      m_dir;
    const ModelCatalog m_models{m_dir.path()};
    std::unique_ptr<UiLanguage> m_language;
};

AppSettings SettingsDialogTest::press(const AppSettings& s, QDialogButtonBox::ButtonRole role)
{
    SettingsDialog dlg(s, microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    button(dlg, role)->click();
    return dlg.settings();
}

// resetShowsTheDefaults() finds a preference the dialog misses only if one of
// the two starting points changes it.  What is stored tells: that is every one.
void SettingsDialogTest::everyPreferenceIsCovered()
{
    const QStringList defaults   = stored(AppSettings{});
    const QStringList everything = stored(everythingChanged());
    const QStringList others     = stored(otherChoices());
    QCOMPARE(everything.size(), defaults.size());
    QCOMPARE(others.size(), defaults.size());
    for (qsizetype i = 0; i < defaults.size(); ++i) {
        if (!defaults[i].startsWith(QLatin1String("settings/version ")))
            QVERIFY2(everything[i] != defaults[i] || others[i] != defaults[i],
                     qPrintable(defaults[i]));
    }
}

void SettingsDialogTest::settingsRoundTrip_data()
{
    QTest::addColumn<AppSettings>("start");
    QTest::newRow("everything changed") << everythingChanged();
    QTest::newRow("the other choices")  << otherChoices();
}

void SettingsDialogTest::settingsRoundTrip()
{
    QFETCH(AppSettings, start);
    compareAll(start.normalized(m_models), start);   // a valid starting point
    compareAll(press(start, QDialogButtonBox::AcceptRole), start);
}

void SettingsDialogTest::resetShowsTheDefaults_data() { settingsRoundTrip_data(); }

// Also what finds a preference without a control: it would keep the value the
// dialog was opened with.
void SettingsDialogTest::resetShowsTheDefaults()
{
    QFETCH(AppSettings, start);
    SettingsDialog dlg(start, microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    button(dlg, QDialogButtonBox::ResetRole)->click();
    button(dlg, QDialogButtonBox::AcceptRole)->click();
    compareAll(dlg.settings(), AppSettings{}.normalized(m_models));
}

// With the defaults the rules decide these two, whatever their controls hold,
// so a reset says nothing about them.
void SettingsDialogTest::controlsTheRulesResetAreBoundToo()
{
    AppSettings want = everythingChanged();
    SettingsDialog dlg(want, microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    auto* language = dlg.findChild<QComboBox*>("sttLanguage");
    auto* hide     = dlg.findChild<QCheckBox*>("edgeHide");
    QCOMPARE(language->currentData().toString(), want.sttLanguage);
    QCOMPARE(hide->isChecked(), want.edgeHide);

    want.sttLanguage = QStringLiteral("de");
    want.edgeHide    = false;
    selectData(language, want.sttLanguage);
    hide->setChecked(want.edgeHide);
    button(dlg, QDialogButtonBox::AcceptRole)->click();
    compareAll(dlg.settings(), want);
}

void SettingsDialogTest::cancelKeepsTheSettings()
{
    const AppSettings s = everythingChanged();
    SettingsDialog dlg(s, microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    dlg.findChild<QCheckBox*>("startMinimized")->setChecked(false);
    button(dlg, QDialogButtonBox::RejectRole)->click();
    QCOMPARE(dlg.result(), int(QDialog::Rejected));
    compareAll(dlg.settings(), s);
}

void SettingsDialogTest::rulesDisableWhatTheyWouldUndo()
{
    SettingsDialog dlg(everythingChanged(), microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    auto* model    = dlg.findChild<QComboBox*>("sttModel");
    auto* language = dlg.findChild<QComboBox*>("sttLanguage");
    auto* mode     = dlg.findChild<QComboBox*>("injectMode");
    auto* partials = dlg.findChild<QCheckBox*>("injectPartials");
    auto* lock     = dlg.findChild<QComboBox*>("edgeLock");
    auto* hide     = dlg.findChild<QCheckBox*>("edgeHide");
    QVERIFY(model && language && mode && partials && lock && hide);

    QVERIFY(language->isEnabled());
    selectData(model, QStringLiteral("ggml-tiny.en.bin"));
    QVERIFY(!language->isEnabled());
    QCOMPARE(language->currentData().toString(), QStringLiteral("en"));   // what it decodes
    selectData(model, QStringLiteral("ggml-base.bin"));
    QVERIFY(language->isEnabled());

    QVERIFY(partials->isEnabled());
    selectData(mode, int(InjectionMode::ClipboardPaste));
    QVERIFY(!partials->isEnabled());

    auto* format = dlg.findChild<QCheckBox*>("autoFormat");
    auto* within = dlg.findChild<QCheckBox*>("inlineCommands");
    QVERIFY(format && within);
    QVERIFY(!within->isEnabled());   // auto-format is off here
    format->setChecked(true);
    QVERIFY(within->isEnabled());
    within->setChecked(true);
    format->setChecked(false);
    QVERIFY(!within->isEnabled());

    QVERIFY(hide->isEnabled());
    selectData(lock, int(EdgeLock::None));
    QVERIFY(!hide->isEnabled());

    // Disabled, but still checked: normalized() is what drops them.
    button(dlg, QDialogButtonBox::AcceptRole)->click();
    QCOMPARE(dlg.settings().injectPartials, false);
    QCOMPARE(dlg.settings().edgeHide, false);
    QCOMPARE(dlg.settings().inlineCommands, false);
}

void SettingsDialogTest::startMinimizedIsShown()
{
    SettingsDialog dlg(AppSettings{}, microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    auto* tabs = dlg.findChild<QTabWidget*>();
    tabs->setCurrentIndex(0);   // Window
    dlg.show();
    QVERIFY(dlg.findChild<QCheckBox*>("startMinimized")->isVisible());
}

void SettingsDialogTest::microphonesAreListed()
{
    AppSettings s;
    s.inputDevice = QStringLiteral("unplugged");
    SettingsDialog dlg(s, microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    auto* mic = dlg.findChild<QComboBox*>("inputDevice");
    QVERIFY(mic);
    QCOMPARE(mic->count(), 3);
    QCOMPARE(mic->itemText(0), QStringLiteral("System default"));
    QCOMPARE(mic->itemText(1), QStringLiteral("Built-in Microphone (default)"));
    QCOMPARE(mic->itemText(2), QStringLiteral("USB Headset"));
    QCOMPARE(mic->currentIndex(), 0);   // a device that is gone: the system default

    button(dlg, QDialogButtonBox::AcceptRole)->click();
    QVERIFY(dlg.settings().inputDevice.isEmpty());
}

// A model put in the folder by hand is offered by its file name, and allows a
// speech language if it is multilingual.
void SettingsDialogTest::theUsersModelsAreListed()
{
    QTemporaryDir models;
    const ModelCatalog catalog(models.path());
    const QString name = QStringLiteral("mine.bin");
    QFile file(models.filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(TestModel::multilingual());
    file.close();

    SettingsDialog dlg(AppSettings{}, microphones(), &catalog, &canType, kPermissionPage, m_language.get());
    auto* model    = dlg.findChild<QComboBox*>("sttModel");
    auto* language = dlg.findChild<QComboBox*>("sttLanguage");
    QCOMPARE(model->findText(name), model->count() - 1);
    QVERIFY(!language->isEnabled());
    selectData(model, name);
    QVERIFY(language->isEnabled());
    selectData(language, QStringLiteral("fr"));

    button(dlg, QDialogButtonBox::AcceptRole)->click();
    QCOMPARE(dlg.settings().sttModel, name);
    QCOMPARE(dlg.settings().sttLanguage, QStringLiteral("fr"));

    // The file is gone: still listed and chosen, and OK keeps it.
    QVERIFY(file.remove());
    SettingsDialog again(dlg.settings(), microphones(), &catalog, &canType, kPermissionPage, m_language.get());
    model = again.findChild<QComboBox*>("sttModel");
    QCOMPARE(model->currentText(), QStringLiteral("mine.bin (not found)"));
    button(again, QDialogButtonBox::AcceptRole)->click();
    compareAll(again.settings(), dlg.settings());
}

void SettingsDialogTest::typingProblemShowsUntilItIsFixed()
{
    QString problem = QStringLiteral("No permission.");
    SettingsDialog dlg(AppSettings{}, microphones(), &m_models, [&]{ return problem; }, kPermissionPage,
                       m_language.get());
    auto* label = dlg.findChild<QLabel*>("typingProblem");
    QVERIFY(label);
    QCOMPARE(label->text(), problem);
    QVERIFY(!label->isHidden());
    auto* open = dlg.findChild<QPushButton*>("openAccessibility");
    QVERIFY(open && !open->isHidden());

    // The user goes to the system's settings, fixes it and comes back.
    dlg.show();
    QVERIFY(QTest::qWaitForWindowActive(&dlg));
    QWidget elsewhere;
    elsewhere.show();
    elsewhere.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&elsewhere));
    problem.clear();
    QVERIFY(!label->isHidden());   // not asked again yet
    dlg.activateWindow();
    QTRY_VERIFY(label->isHidden());
    QVERIFY(open->isHidden());
}

// Stands in for the system's settings: keeps the URLs it is asked to open.
class UrlCatcher : public QObject
{
    Q_OBJECT
public:
    QList<QUrl> urls;
public slots:
    void open(const QUrl& url) { urls << url; }
};

void SettingsDialogTest::permissionPageIsOpenedWhereThereIsOne()
{
    UrlCatcher catcher;
    QDesktopServices::setUrlHandler(kPermissionPage.scheme(), &catcher, "open");
    const auto problem = []{ return QStringLiteral("No permission."); };
    {
        SettingsDialog dlg(AppSettings{}, microphones(), &m_models, problem, kPermissionPage, m_language.get());
        dlg.findChild<QPushButton*>("openAccessibility")->click();
    }
    QDesktopServices::unsetUrlHandler(kPermissionPage.scheme());
    QCOMPARE(catcher.urls, QList<QUrl>{kPermissionPage});

    // An OS without such a page: the problem still shows, without a button.
    SettingsDialog dlg(AppSettings{}, microphones(), &m_models, problem, QUrl(), m_language.get());
    QVERIFY(!dlg.findChild<QLabel*>("typingProblem")->isHidden());
    QVERIFY(!dlg.findChild<QPushButton*>("openAccessibility"));
}

// The controls are built without text and retranslateUi() writes it all, so
// a control it misses shows blank.
void SettingsDialogTest::everyControlHasText()
{
    SettingsDialog dlg(AppSettings{}, microphones(), &m_models, &canType, kPermissionPage, m_language.get());
    QVERIFY(!dlg.windowTitle().isEmpty());

    for (const QCheckBox* c : dlg.findChildren<QCheckBox*>())
        QVERIFY2(!c->text().isEmpty(), qPrintable(c->objectName()));
    for (const QPushButton* b : dlg.findChildren<QPushButton*>())
        QVERIFY2(!b->text().isEmpty() || !b->icon().isNull(), qPrintable(b->objectName()));
    for (const QLabel* l : dlg.findChildren<QLabel*>())
        QVERIFY2(l->isHidden() || !l->text().isEmpty() || !l->pixmap().isNull(), qPrintable(l->objectName()));
    for (const QComboBox* c : dlg.findChildren<QComboBox*>())
        for (int i = 0; i < c->count(); ++i)
            QVERIFY2(!c->itemText(i).isEmpty(),
                     qPrintable(QStringLiteral("%1 item %2").arg(c->objectName()).arg(i)));
    const QTabWidget* tabs = dlg.findChild<QTabWidget*>();
    for (int i = 0; i < tabs->count(); ++i)
        QVERIFY(!tabs->tabText(i).isEmpty());
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    SettingsDialogTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_settingsdialog.moc"
