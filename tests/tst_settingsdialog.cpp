#include <QtTest>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>

#include "settingsdialog.h"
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

// Every preference changed from its default, and still valid (normalized).
AppSettings everythingChanged()
{
    AppSettings s;
    s.windowOpacity    = 0.55;
    s.alwaysOnTop      = false;
    s.startMinimized   = true;
    s.xMinimizesApp    = true;
    s.launchOnStartup  = true;
    s.audioFeedback    = true;
    s.inputDevice      = QStringLiteral("usb");
    s.sttModel         = QStringLiteral("ggml-base.bin");   // multilingual
    s.sttLanguage      = QStringLiteral("fr");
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

void compareAll(const AppSettings& got, const AppSettings& want)
{
    QCOMPARE(got.windowOpacity,    want.windowOpacity);
    QCOMPARE(got.alwaysOnTop,      want.alwaysOnTop);
    QCOMPARE(got.startMinimized,   want.startMinimized);
    QCOMPARE(got.xMinimizesApp,    want.xMinimizesApp);
    QCOMPARE(got.launchOnStartup,  want.launchOnStartup);
    QCOMPARE(got.audioFeedback,    want.audioFeedback);
    QCOMPARE(got.inputDevice,      want.inputDevice);
    QCOMPARE(got.sttModel,         want.sttModel);
    QCOMPARE(got.sttLanguage,      want.sttLanguage);
    QCOMPARE(int(got.injectionMode), int(want.injectionMode));
    QCOMPARE(got.injectPartials,   want.injectPartials);
    QCOMPARE(got.autoFormat,       want.autoFormat);
    QCOMPARE(got.hotkey,           want.hotkey);
    QCOMPARE(got.hotkeyPushToTalk, want.hotkeyPushToTalk);
    QCOMPARE(got.commands,         want.commands);
    QCOMPARE(got.language,         want.language);
    QCOMPARE(int(got.edgeLock),    int(want.edgeLock));
    QCOMPARE(got.edgeHide,         want.edgeHide);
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

    void everySettingRoundTrips();
    void theOtherChoicesRoundTripToo();
    void resetShowsTheDefaults();
    void cancelKeepsTheSettings();
    void rulesDisableWhatTheyWouldUndo();
    void startMinimizedIsShown();
    void microphonesAreListed();
    void typingProblemShowsUntilItIsFixed();
    void everyControlHasText();

private:
    // Open a dialog on `s`, press the button with `role`, return what it holds.
    AppSettings press(const AppSettings& s, QDialogButtonBox::ButtonRole role);

    std::unique_ptr<UiLanguage> m_language;
};

AppSettings SettingsDialogTest::press(const AppSettings& s, QDialogButtonBox::ButtonRole role)
{
    SettingsDialog dlg(s, microphones(), &canType, m_language.get());
    button(dlg, role)->click();
    return dlg.settings();
}

void SettingsDialogTest::everySettingRoundTrips()
{
    const AppSettings s = everythingChanged();
    compareAll(s.normalized(), s);   // a valid starting point
    compareAll(press(s, QDialogButtonBox::AcceptRole), s);
}

void SettingsDialogTest::theOtherChoicesRoundTripToo()
{
    AppSettings s = everythingChanged();
    s.sttModel       = QStringLiteral("ggml-tiny.en.bin");   // English-only
    s.sttLanguage    = QStringLiteral("en");
    s.injectionMode  = InjectionMode::ClipboardPaste;
    s.injectPartials = false;
    s.edgeLock       = EdgeLock::Left;
    s.edgeHide       = false;
    s.windowOpacity  = AppSettings::kMinOpacity;
    compareAll(s.normalized(), s);
    compareAll(press(s, QDialogButtonBox::AcceptRole), s);
}

void SettingsDialogTest::resetShowsTheDefaults()
{
    SettingsDialog dlg(everythingChanged(), microphones(), &canType, m_language.get());
    button(dlg, QDialogButtonBox::ResetRole)->click();
    button(dlg, QDialogButtonBox::AcceptRole)->click();
    compareAll(dlg.settings(), AppSettings{}.normalized());
}

void SettingsDialogTest::cancelKeepsTheSettings()
{
    const AppSettings s = everythingChanged();
    SettingsDialog dlg(s, microphones(), &canType, m_language.get());
    dlg.findChild<QCheckBox*>("startMinimized")->setChecked(false);
    button(dlg, QDialogButtonBox::RejectRole)->click();
    QCOMPARE(dlg.result(), int(QDialog::Rejected));
    compareAll(dlg.settings(), s);
}

void SettingsDialogTest::rulesDisableWhatTheyWouldUndo()
{
    SettingsDialog dlg(everythingChanged(), microphones(), &canType, m_language.get());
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

    QVERIFY(hide->isEnabled());
    selectData(lock, int(EdgeLock::None));
    QVERIFY(!hide->isEnabled());

    // Disabled, but still checked: normalized() is what drops them.
    button(dlg, QDialogButtonBox::AcceptRole)->click();
    QCOMPARE(dlg.settings().injectPartials, false);
    QCOMPARE(dlg.settings().edgeHide, false);
}

void SettingsDialogTest::startMinimizedIsShown()
{
    SettingsDialog dlg(AppSettings{}, microphones(), &canType, m_language.get());
    auto* tabs = dlg.findChild<QTabWidget*>();
    tabs->setCurrentIndex(0);   // Window
    dlg.show();
    QVERIFY(dlg.findChild<QCheckBox*>("startMinimized")->isVisible());
}

void SettingsDialogTest::microphonesAreListed()
{
    AppSettings s;
    s.inputDevice = QStringLiteral("unplugged");
    SettingsDialog dlg(s, microphones(), &canType, m_language.get());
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

void SettingsDialogTest::typingProblemShowsUntilItIsFixed()
{
    QString problem = QStringLiteral("No permission.");
    SettingsDialog dlg(AppSettings{}, microphones(), [&]{ return problem; }, m_language.get());
    auto* label = dlg.findChild<QLabel*>("typingProblem");
    QVERIFY(label);
    QCOMPARE(label->text(), problem);
    QVERIFY(!label->isHidden());
#ifdef Q_OS_MACOS
    auto* open = dlg.findChild<QPushButton*>("openAccessibility");
    QVERIFY(open && !open->isHidden());
#endif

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
#ifdef Q_OS_MACOS
    QVERIFY(open->isHidden());
#endif
}

// The controls are built without text and retranslateUi() writes it all, so
// a control it misses shows blank.
void SettingsDialogTest::everyControlHasText()
{
    SettingsDialog dlg(AppSettings{}, microphones(), &canType, m_language.get());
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
