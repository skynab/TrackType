#include <QtTest>
#include <QGuiApplication>
#include <QKeySequence>
#include <QSettings>
#include <QTemporaryDir>

#include <memory>

#include "appcontroller.h"
#include "fakes.h"
#include "modelprovisioner.h"
#include "systemintegration.h"

// SystemIntegration over an AppController (with the session's fakes) and a
// recorder for the OS calls: what reaches the OS at launch and after each
// Settings change, and what the user is told when the hotkey is refused.
// Runs on the offscreen platform (forced in main() below) for QKeySequence.

namespace {

// The OS as SystemIntegration sees it, recording each call.
struct FakeOs
{
    QStringList calls;
    bool acceptHotkey = true;   // what registering answers
    bool supported    = true;   // whether the key could be a hotkey at all
    QString launchError;        // what setting launch at login answers

    SystemIntegration::Os os()
    {
        return {
            [this](const QKeySequence& seq){
                calls << QStringLiteral("hotkey:") + seq.toString();
                return acceptHotkey;
            },
            [this](const QKeySequence&){ return supported; },
            [this](bool enable){
                calls << (enable ? QStringLiteral("launch:on") : QStringLiteral("launch:off"));
                return launchError;
            },
            [this](const QString& language){ calls << QStringLiteral("language:") + language; },
        };
    }
};

// One warning() as it came.
struct Warning
{
    QString text;
    bool    interrupt;
};

} // namespace

class SystemIntegrationTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void languageIsSetAtOnce();
    void startReassertsLaunchAtLogin();
    void startLeavesAnOptedOutLoginEntryAlone();
    void failedLoginEntryIsReported();
    void startRegistersTheSavedHotkey();
    void hotkeyRefusedAtLaunchIsReportedQuietly();
    void keyWithoutANativeKeyIsSaidSo();
    void applyReconcilesTheOsEveryTime();
    void newHotkeyIsRegisteredAndARefusalInterrupts();

private:
    // An AppController with `settings` saved, and SystemIntegration over it.
    void make(const AppSettings& settings);
    QList<Warning> warnings() const;

    QTemporaryDir              m_dir;
    const ModelCatalog         m_catalog{m_dir.filePath(QStringLiteral("models"))};
    int                        m_storeCount = 0;
    std::unique_ptr<QSettings> m_store;
    FakeSource                 m_source;
    FakeEngine                 m_engine;
    FakeSink                   m_sink;
    std::unique_ptr<ModelProvisioner>  m_models;
    std::unique_ptr<AppController>     m_app;
    FakeOs                             m_os;
    std::unique_ptr<SystemIntegration> m_system;
    std::unique_ptr<QSignalSpy>        m_warnings;
};

void SystemIntegrationTest::init()
{
    QVERIFY(m_dir.isValid());
    m_os = FakeOs{};
}

void SystemIntegrationTest::cleanup()
{
    m_warnings.reset();
    m_system.reset();
    m_app.reset();
    m_models.reset();
    m_store.reset();
}

void SystemIntegrationTest::make(const AppSettings& settings)
{
    // A new file each time: QSettings caches an open file per process.
    m_store = std::make_unique<QSettings>(
        m_dir.filePath(QStringLiteral("settings%1.ini").arg(++m_storeCount)), QSettings::IniFormat);
    settings.save(*m_store);
    m_models = std::make_unique<ModelProvisioner>(m_catalog.modelsDir());
    m_app = std::make_unique<AppController>(&m_source, &m_engine, &m_sink, m_models.get(),
                                            &m_catalog, m_store.get());
    m_system = std::make_unique<SystemIntegration>(m_app.get(), m_os.os());
    m_warnings = std::make_unique<QSignalSpy>(m_system.get(), &SystemIntegration::warning);
}

QList<Warning> SystemIntegrationTest::warnings() const
{
    QList<Warning> out;
    for (const QList<QVariant>& args : *m_warnings)
        out << Warning{args.at(0).toString(), args.at(1).toBool()};
    return out;
}

void SystemIntegrationTest::languageIsSetAtOnce()
{
    AppSettings s;
    s.language = QStringLiteral("fr");
    make(s);
    QCOMPARE(m_os.calls, QStringList{QStringLiteral("language:fr")});
}

void SystemIntegrationTest::startReassertsLaunchAtLogin()
{
    AppSettings s;
    s.launchOnStartup = true;
    make(s);
    QVERIFY(!m_os.calls.contains(QStringLiteral("launch:on")));   // no window to report to yet
    m_system->start();
    QVERIFY(m_os.calls.contains(QStringLiteral("launch:on")));
    QVERIFY(warnings().isEmpty());
}

void SystemIntegrationTest::startLeavesAnOptedOutLoginEntryAlone()
{
    make(AppSettings{});
    m_system->start();
    QVERIFY(m_os.calls.filter(QStringLiteral("launch:")).isEmpty());
}

// Quietly, unless it is what the user just asked for.
void SystemIntegrationTest::failedLoginEntryIsReported()
{
    AppSettings on;
    on.launchOnStartup = true;
    make(on);
    m_os.launchError = QStringLiteral("Disk full.");
    m_system->start();
    QCOMPARE(warnings().size(), 1);
    QVERIFY(!warnings()[0].interrupt);
    QVERIFY(warnings()[0].text.contains(QStringLiteral("could not be set to launch")));
    QVERIFY(warnings()[0].text.contains(QStringLiteral("Disk full.")));

    m_app->applySettings(on);   // something else was changed, say
    QCOMPARE(warnings().size(), 2);
    QVERIFY(!warnings()[1].interrupt);

    AppSettings off = on;
    off.launchOnStartup = false;
    m_app->applySettings(off);
    QCOMPARE(warnings().size(), 3);
    QVERIFY(warnings()[2].interrupt);
    QVERIFY(warnings()[2].text.contains(QStringLiteral("kept from launching")));
}

void SystemIntegrationTest::startRegistersTheSavedHotkey()
{
    AppSettings s;
    s.hotkey = QStringLiteral("Ctrl+Alt+D");
    make(s);
    m_os.calls.clear();

    m_system->start();
    QCOMPARE(m_os.calls, QStringList{QStringLiteral("hotkey:Ctrl+Alt+D")});
    QVERIFY(warnings().isEmpty());
}

void SystemIntegrationTest::hotkeyRefusedAtLaunchIsReportedQuietly()
{
    AppSettings s;
    s.hotkey = QStringLiteral("Ctrl+Alt+D");
    make(s);
    m_os.acceptHotkey = false;

    m_system->start();
    const QList<Warning> w = warnings();
    QCOMPARE(w.size(), 1);
    QVERIFY(!w[0].interrupt);   // a notification, not a box at launch
    QVERIFY(w[0].text.contains(QKeySequence(QStringLiteral("Ctrl+Alt+D"))
                                   .toString(QKeySequence::NativeText)));
    QVERIFY(w[0].text.contains(QStringLiteral("Another application")));
}

void SystemIntegrationTest::keyWithoutANativeKeyIsSaidSo()
{
    AppSettings s;
    s.hotkey = QStringLiteral("Ctrl+Alt+D");
    make(s);
    m_os.acceptHotkey = false;
    m_os.supported    = false;

    m_system->start();
    QCOMPARE(warnings().size(), 1);
    QVERIFY(warnings()[0].text.contains(QStringLiteral("cannot be used as a global hotkey")));
}

// Applied settings reach the OS even when unchanged (an entry lost outside
// the app is put back), but the hotkey is registered again only when it
// changed.
void SystemIntegrationTest::applyReconcilesTheOsEveryTime()
{
    AppSettings s;
    s.hotkey = QStringLiteral("Ctrl+Alt+D");
    make(s);
    m_system->start();
    m_os.calls.clear();

    m_app->applySettings(m_app->settings());
    QCOMPARE(m_os.calls, (QStringList{QStringLiteral("language:en"), QStringLiteral("launch:off")}));

    AppSettings on = m_app->settings();
    on.launchOnStartup = true;
    on.language = QStringLiteral("ja");
    m_os.calls.clear();
    m_app->applySettings(on);
    QCOMPARE(m_os.calls, (QStringList{QStringLiteral("language:ja"), QStringLiteral("launch:on")}));
    QVERIFY(warnings().isEmpty());
}

void SystemIntegrationTest::newHotkeyIsRegisteredAndARefusalInterrupts()
{
    make(AppSettings{});
    m_system->start();
    m_os.calls.clear();
    m_os.acceptHotkey = false;

    AppSettings s = m_app->settings();
    s.hotkey = QStringLiteral("Ctrl+Shift+F5");
    m_app->applySettings(s);
    QVERIFY(m_os.calls.contains(QStringLiteral("hotkey:Ctrl+Shift+F5")));
    const QList<Warning> w = warnings();
    QCOMPARE(w.size(), 1);
    QVERIFY(w[0].interrupt);   // the user just picked it: say so now
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    SystemIntegrationTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_systemintegration.moc"
