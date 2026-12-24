#include <QtTest>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>

#include <memory>

#include "appcontroller.h"
#include "fakes.h"
#include "historydialog.h"
#include "modelprovisioner.h"
#include "setupdialog.h"
#include "transcripthistory.h"

// The first-run setup and the history's window, over a real AppController with
// fakes.  Runs on the offscreen platform.
class SetupDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void onlyNewUsersNeedIt();
    void choicesAreAppliedAtOnce();
    void dictateFollowsTheSession();
    void typingProblemShows();
    void historyShowsCopiesAndClears();
    void historyKeepsWhatCouldNotBeTyped();

private:
    void makeApp();

    QTemporaryDir                     m_dir;
    int                               m_count = 0;
    std::unique_ptr<QSettings>        m_store;
    std::unique_ptr<FakeSource>       m_source;
    std::unique_ptr<FakeEngine>       m_engine;
    std::unique_ptr<FakeSink>         m_sink;
    std::unique_ptr<ModelCatalog>     m_catalog;
    std::unique_ptr<ModelProvisioner> m_models;
    std::unique_ptr<AppController>    m_app;
};

void SetupDialogTest::init()
{
    m_store = std::make_unique<QSettings>(
        m_dir.filePath(QStringLiteral("settings-%1.ini").arg(++m_count)), QSettings::IniFormat);
    m_source  = std::make_unique<FakeSource>();
    m_source->devices = {{QStringLiteral("mic-1"), QStringLiteral("Desk mic"), false}};
    m_engine  = std::make_unique<FakeEngine>();
    m_sink    = std::make_unique<FakeSink>();
    m_catalog = std::make_unique<ModelCatalog>(m_dir.path());
    m_models  = std::make_unique<ModelProvisioner>(m_dir.path());
    makeApp();
}

void SetupDialogTest::makeApp()
{
    m_app.reset();
    m_app = std::make_unique<AppController>(m_source.get(), m_engine.get(), m_sink.get(),
                                            m_models.get(), m_catalog.get(), m_store.get());
}

void SetupDialogTest::cleanup()
{
    m_app.reset();
}

void SetupDialogTest::onlyNewUsersNeedIt()
{
    QVERIFY(m_app->needsSetup());
    {
        SetupDialog dlg(m_app.get(), QUrl());
        dlg.show();
        dlg.close();   // however it is closed
    }
    QVERIFY(!m_app->needsSetup());
    makeApp();
    QVERIFY(!m_app->needsSetup());

    m_store->clear();   // a build from before versions
    m_store->setValue(QStringLiteral("window/opacity"), 1.0);
    makeApp();
    QVERIFY(!m_app->needsSetup());
}

void SetupDialogTest::choicesAreAppliedAtOnce()
{
    SetupDialog dlg(m_app.get(), QUrl());
    auto* mic = dlg.findChild<QComboBox*>("setupMicrophone");
    mic->setCurrentIndex(mic->findData(QStringLiteral("mic-1")));
    QCOMPARE(m_source->device, QStringLiteral("mic-1"));

    auto* hotkey = dlg.findChild<QKeySequenceEdit*>("setupHotkey");
    hotkey->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+D")));
    emit hotkey->editingFinished();
    QCOMPARE(m_app->settings().hotkey, QStringLiteral("Ctrl+Alt+D"));
    dlg.findChild<QCheckBox*>("setupPushToTalk")->click();
    QVERIFY(m_app->settings().hotkeyPushToTalk);
    dlg.findChild<QCheckBox*>("setupUpdates")->click();
    QVERIFY(!m_app->settings().checkForUpdates);
    // None of it undid another.
    QCOMPARE(m_app->settings().inputDevice, QStringLiteral("mic-1"));
    QVERIFY(m_app->needsSetup());   // until it is closed
}

void SetupDialogTest::dictateFollowsTheSession()
{
    SetupDialog dlg(m_app.get(), QUrl());
    auto* dictate = dlg.findChild<QPushButton*>("setupDictate");
    QVERIFY(!dictate->isEnabled());
    m_engine->finishLoading();
    QVERIFY(dictate->isEnabled());
    QCOMPARE(dictate->focusPolicy(), Qt::NoFocus);   // the words go to the field
    dictate->click();
    QVERIFY(m_app->isDictating());
    QVERIFY(dictate->isChecked());
    dlg.findChild<QPushButton*>("setupDone")->click();
    QVERIFY(!m_app->isDictating());
}

void SetupDialogTest::typingProblemShows()
{
    m_sink->problem = QStringLiteral("No permission.");
    SetupDialog dlg(m_app.get(), QUrl(QStringLiteral("x-test:page")));
    auto* problem = dlg.findChild<QLabel*>("typingProblem");
    QVERIFY(!problem->isHidden());
    QCOMPARE(problem->text(), QStringLiteral("No permission."));
    m_sink->problem.clear();
    emit m_app->stateChanged();
    QVERIFY(problem->isHidden());
}

void SetupDialogTest::historyShowsCopiesAndClears()
{
    TranscriptHistory history;
    history.setEnabled(true);
    HistoryDialog dlg(&history);
    auto* copy = dlg.findChild<QPushButton*>("copy");
    QVERIFY(!copy->isEnabled());
    history.add(QStringLiteral("First."));
    history.add(QStringLiteral("Second."));
    auto* list = dlg.findChild<QListWidget*>("history");
    QCOMPARE(list->count(), 2);
    list->setCurrentRow(1);
    copy->click();
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("First."));
    dlg.findChild<QPushButton*>("clear")->click();
    QVERIFY(history.entries().isEmpty());
    QVERIFY(!copy->isEnabled());
}

void SetupDialogTest::historyKeepsWhatCouldNotBeTyped()
{
    AppSettings s;
    s.keepHistory = true;
    m_app->applySettings(s);
    m_engine->finishLoading();
    m_app->setDictating(true);
    m_sink->refusal = QStringLiteral("Refused.");
    emit m_engine->finalTranscript(QStringLiteral("Hello there."));
    QCOMPARE(m_app->history()->entries().size(), 1);
    QCOMPARE(m_app->history()->entries().at(0).text, QStringLiteral("Hello there."));

    m_app->togglePause();   // what is said now is not meant for typing
    emit m_engine->finalTranscript(QStringLiteral("Aside."));
    QCOMPARE(m_app->history()->entries().size(), 1);
}

QTEST_MAIN(SetupDialogTest)
#include "tst_setupdialog.moc"
