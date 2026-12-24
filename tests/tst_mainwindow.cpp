#include <QtTest>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QProgressDialog>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

#include "appcontroller.h"
#include "fakes.h"
#include "mainwindow.h"
#include "modeldialogs.h"
#include "modelprovisioner.h"
#include "settingsdialog.h"
#include "statusdisplay.h"
#include "testmodel.h"
#include "transcriptpreview.h"
#include "traymenu.h"
#include "uilanguage.h"

// MainWindow (the toolbar) and its ModelDialogs over a real AppController,
// with fakes for the microphone, recognizer and focused window, stand-in
// model files (downloads come from file:// copies), and a new settings file
// for each test.  Runs on the offscreen platform.
class MainWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void toolbarFollowsTheState();
    void failedStartLeavesTheButtonUp();
    void appliedSettingsReachTheWindow();
    void alwaysOnTopKeepsAHiddenWindowHidden();
    void savedPositionIsRestored();
    void offScreenPositionFallsBack();
    void downloadShowsProgressUntilLoading();
    void closingTheDownloadDialogIsNotACancel();
    void unusableModelOffersDownloadAgain();
    void theUsersOwnModelIsLoadedAndNeverDownloaded();
    void trayShowsAndHidesTheWindow();
    void closingHidesOrQuits_data();
    void closingHidesOrQuits();
    void trayQuitsWhateverClosingDoes();
    void onlyOneSettingsDialog();
    void unpluggedMicrophoneShows();
    void previewFollowsTheDirection();

private:
    // The controller over the fakes, with `settings` saved, and the window.
    void makeWindow(const AppSettings& settings = AppSettings{},
                    const WindowState& state = WindowState{});
    void makeReady();
    // Run the event loop with `action`; whether it quit the app.
    bool quitsAfter(const std::function<void()>& action);
    QPushButton* button(const char* name) const
    {
        return m_window->findChild<QPushButton*>(QLatin1String(name));
    }
    QString statusText() const
    {
        return m_window->findChild<QLabel*>(QStringLiteral("statusDot"))->toolTip();
    }
    ModelDialogs* dialogs() const { return m_window->findChild<ModelDialogs*>(); }
    QString modelPath(const QString& name) const { return m_dir.filePath(name); }
    ModelInfo standIn(ModelInfo m) const;

    QTemporaryDir                m_dir;
    std::unique_ptr<QSettings>   m_store;
    int                          m_storeCount = 0;
    std::unique_ptr<UiLanguage>  m_language;
    FakeSource*                  m_source = nullptr;
    FakeEngine*                  m_engine = nullptr;
    FakeSink*                    m_sink   = nullptr;
    std::optional<ModelCatalog> m_catalog;   // the real one, of stand-ins
    ModelProvisioner*            m_models = nullptr;
    AppController*               m_app    = nullptr;
    MainWindow*                  m_window = nullptr;
};

void MainWindowTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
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

ModelInfo MainWindowTest::standIn(ModelInfo m) const
{
    m.url    = QUrl::fromLocalFile(m_dir.filePath("remote/" + m.name)).toString();
    m.sha256 = QString::fromLatin1(
        QCryptographicHash::hash("model", QCryptographicHash::Sha256).toHex());
    m.size   = 5;
    return m;
}

void MainWindowTest::init()
{
    m_language = std::make_unique<UiLanguage>(qApp);
    m_source = new FakeSource;
    m_engine = new FakeEngine;
    m_sink   = new FakeSink;
    m_models = new ModelProvisioner(m_dir.path());
    // A new file per test: QSettings caches an open file per process.
    m_store  = std::make_unique<QSettings>(
        m_dir.filePath(QStringLiteral("settings-%1.ini").arg(++m_storeCount)),
        QSettings::IniFormat);
}

void MainWindowTest::cleanup()
{
    // Dialogs left open by a test (parentless when the window was hidden).
    for (QWidget* w : QApplication::topLevelWidgets()) {
        if (w != m_window && (qobject_cast<QMessageBox*>(w) || qobject_cast<QProgressDialog*>(w)))
            delete w;
    }
    delete m_window;
    m_window = nullptr;
    delete m_app;
    m_app = nullptr;
    delete m_models;
    delete m_sink;
    delete m_engine;
    delete m_source;
    m_store.reset();
    m_language.reset();
}

void MainWindowTest::makeWindow(const AppSettings& settings, const WindowState& state)
{
    settings.save(*m_store);
    state.save(*m_store);
    m_app    = new AppController(m_source, m_engine, m_sink, m_models, &*m_catalog, m_store.get());
    m_window = new MainWindow(m_app, m_language.get());
}

void MainWindowTest::makeReady()
{
    m_app->start();
    m_engine->finishLoading();
    QVERIFY(m_app->isReady());
}

// The status dot, the Dictate button and its tooltip show AppController's
// state, and the button drives the session.
void MainWindowTest::toolbarFollowsTheState()
{
    makeWindow();
    QPushButton* dictate = button("dictateButton");
    QVERIFY(dictate);
    QVERIFY(!dictate->isEnabled());
    QCOMPARE(statusText(), StatusDisplay::of(AppController::Status::Starting).text);

    makeReady();
    QVERIFY(dictate->isEnabled());
    QVERIFY(!dictate->isChecked());
    QCOMPARE(dictate->toolTip(), QStringLiteral("Start dictation"));
    QCOMPARE(statusText(), StatusDisplay::of(AppController::Status::Ready).text);

    dictate->click();
    QVERIFY(m_app->isDictating());
    QVERIFY(dictate->isChecked());
    QCOMPARE(dictate->toolTip(), QStringLiteral("Stop dictation"));
    QCOMPARE(statusText(), StatusDisplay::of(AppController::Status::Listening).text);

    m_app->setDictating(false);   // from the hotkey or tray: the button follows
    QVERIFY(!dictate->isChecked());
}

// The button asked to start, but the microphone did not open: it shows what
// happened, not what was asked, and the dot shows why.
void MainWindowTest::failedStartLeavesTheButtonUp()
{
    makeWindow();
    makeReady();
    m_source->failToOpen = true;

    button("dictateButton")->click();
    QVERIFY(!m_app->isDictating());
    QVERIFY(!button("dictateButton")->isChecked());
    QCOMPARE(statusText(), QStringLiteral("No microphone found."));
}

void MainWindowTest::appliedSettingsReachTheWindow()
{
    makeWindow();
    m_window->show();
    QVERIFY(m_window->windowFlags() & Qt::WindowStaysOnTopHint);
    const QString closeTip = button("exitButton")->toolTip();

    AppSettings s = m_app->settings();
    s.windowOpacity = 0.5;
    s.alwaysOnTop   = false;
    s.xMinimizesApp = !s.xMinimizesApp;
    m_app->applySettings(s);

    QVERIFY(qAbs(m_window->windowOpacity() - 0.5) < 0.01);   // kept in 8 bits
    QVERIFY(!(m_window->windowFlags() & Qt::WindowStaysOnTopHint));
    QVERIFY(m_window->isVisible());   // setWindowFlags() hid it; shown again
    QVERIFY(button("exitButton")->toolTip() != closeTip);
}

// Settings opened from the tray while the toolbar is hidden: changing
// "always on top" recreates the window, which must not show it.
void MainWindowTest::alwaysOnTopKeepsAHiddenWindowHidden()
{
    makeWindow();
    QVERIFY(!m_window->isVisible());

    AppSettings s = m_app->settings();
    s.alwaysOnTop = false;
    m_app->applySettings(s);
    QVERIFY(!m_window->isVisible());
}

void MainWindowTest::savedPositionIsRestored()
{
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    WindowState state;
    state.position = screen.topLeft() + QPoint(50, 60);
    makeWindow(AppSettings{}, state);
    QCOMPARE(m_window->pos(), *state.position);
}

// A position no screen shows any more (a monitor unplugged): the top right of
// the primary screen instead.
void MainWindowTest::offScreenPositionFallsBack()
{
    WindowState state;
    state.position = QPoint(-100000, -100000);
    makeWindow(AppSettings{}, state);
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    QCOMPARE(m_window->pos(),
             QPoint(screen.right() - m_window->width() - 20, screen.top() + 40));
}

void MainWindowTest::downloadShowsProgressUntilLoading()
{
    makeWindow();
    QVERIFY(dialogs());
    QVERIFY(!dialogs()->downloadDialog());

    emit m_app->modelDownloadStarted();
    QProgressDialog* dialog = dialogs()->downloadDialog();
    QVERIFY(dialog);
    emit m_app->modelDownloadProgress(50, 200);
    QCOMPARE(dialog->value(), 25);
    emit m_app->modelDownloadProgress(50, -1);   // size unknown: busy
    QCOMPARE(dialog->maximum(), 0);

    emit m_app->modelLoading();
    QVERIFY(!dialogs()->downloadDialog());
}

// The dialog closing (QProgressDialog sends canceled() as it closes) is not
// the user's Cancel: a running download goes on.  The user's Cancel stops it.
void MainWindowTest::closingTheDownloadDialogIsNotACancel()
{
    makeWindow();
    m_app->downloadModelAgain();   // a real (file://) download, still running
    QVERIFY(m_models->isDownloading());
    QVERIFY(dialogs()->downloadDialog());

    emit m_app->modelLoading();
    QVERIFY(!dialogs()->downloadDialog());
    QVERIFY(m_models->isDownloading());

    m_app->downloadModelAgain();
    emit m_app->modelDownloadStarted();   // the dialog again, for this test
    QSignalSpy failed(m_models, &ModelProvisioner::failed);
    QPushButton* cancel = dialogs()->downloadDialog()->findChild<QPushButton*>();
    QVERIFY(cancel);
    cancel->click();
    QCOMPARE(failed.count(), 1);
    QVERIFY(!m_models->isDownloading());
}

// A model that is not usable closes any download dialog, says why, and
// Download Again starts a new download (whose dialog then shows).
void MainWindowTest::unusableModelOffersDownloadAgain()
{
    makeWindow();
    emit m_app->modelDownloadStarted();
    QVERIFY(dialogs()->downloadDialog());

    emit m_app->modelFailed(QStringLiteral("The file is damaged."));
    QVERIFY(!dialogs()->downloadDialog());
    QMessageBox* box = dialogs()->failureMessage();
    QVERIFY(box);
    QVERIFY(box->text().contains(QStringLiteral("The file is damaged.")));

    QSignalSpy started(m_models, &ModelProvisioner::downloadStarted);
    QAbstractButton* again = nullptr;
    for (QAbstractButton* b : box->buttons()) {
        if (b->text() == QStringLiteral("Download Again"))
            again = b;
    }
    QVERIFY(again);
    again->click();
    QCOMPARE(started.count(), 1);
    QVERIFY(dialogs()->downloadDialog());
}

// A model put in the folder by hand, chosen in Settings: loaded like any other,
// and if the recognizer cannot, there is no Download Again.
void MainWindowTest::theUsersOwnModelIsLoadedAndNeverDownloaded()
{
    const QString name = QStringLiteral("mine.bin");
    QFile file(modelPath(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(TestModel::english());
    file.close();

    makeWindow();
    makeReady();
    AppSettings s = m_app->settings();
    s.sttModel = name;
    m_app->applySettings(s);
    QCOMPARE(m_engine->loadedPath, modelPath(name));

    emit m_engine->modelLoadFailed(QStringLiteral("It would not load."));
    QMessageBox* box = dialogs()->failureMessage();
    QVERIFY(box);
    QVERIFY(box->text().contains(QStringLiteral("It would not load.")));
    QVERIFY(box->text().contains(QStringLiteral("Settings")));
    QCOMPARE(box->buttons().size(), 1);
    QCOMPARE(box->standardButton(box->buttons().first()), QMessageBox::Close);
    box->buttons().first()->click();
    QVERIFY(!m_models->isDownloading());
}

// The tray's Show / Hide and a click on its icon do the same.
void MainWindowTest::trayShowsAndHidesTheWindow()
{
    makeWindow();
    m_window->hide();
    auto* tray = m_window->findChild<TrayMenu*>();
    QVERIFY(tray);
    // Another window has the focus each time the toolbar comes back, as in use.
    // (The offscreen platform needs it too: it does not report that a hidden
    // window lost the focus, so showing the same one again would change nothing.)
    QWidget other;
    other.show();
    for (const auto& request : {&TrayMenu::showHideRequested, &TrayMenu::iconActivated}) {
        other.activateWindow();
        QTRY_VERIFY(other.isActiveWindow());
        emit (tray->*request)();
        QVERIFY(m_window->isVisible());
        QTRY_VERIFY(m_window->isActiveWindow());
        emit (tray->*request)();
        QVERIFY(!m_window->isVisible());
    }
}

bool MainWindowTest::quitsAfter(const std::function<void()>& action)
{
    constexpr int kStillRunning = 9;
    qApp->setQuitOnLastWindowClosed(false);   // as main.cpp does
    QTimer::singleShot(0, m_window, action);
    QTimer giveUp;
    connect(&giveUp, &QTimer::timeout, qApp, []{ QCoreApplication::exit(kStillRunning); });
    giveUp.start(500);
    return qApp->exec() != kStillRunning;
}

void MainWindowTest::closingHidesOrQuits_data()
{
    QTest::addColumn<bool>("xMinimizes");
    QTest::addColumn<bool>("byButton");
    QTest::newRow("X quits")              << false << true;
    QTest::newRow("window close quits")   << false << false;
    QTest::newRow("X hides")              << true  << true;
    QTest::newRow("window close hides")   << true  << false;
}

// The X button and closing the window any other way do the same.
void MainWindowTest::closingHidesOrQuits()
{
    QFETCH(bool, xMinimizes);
    QFETCH(bool, byButton);
    AppSettings s;
    s.xMinimizesApp = xMinimizes;
    makeWindow(s);
    m_window->show();
    const bool quit = quitsAfter([&]{
        if (byButton)
            button("exitButton")->click();
        else
            m_window->close();
    });
    QCOMPARE(quit, !xMinimizes);
    QVERIFY(!m_window->isVisible());
}

void MainWindowTest::trayQuitsWhateverClosingDoes()
{
    AppSettings s;
    s.xMinimizesApp = true;
    makeWindow(s);
    m_window->show();
    QVERIFY(quitsAfter([&]{ emit m_window->findChild<TrayMenu*>()->quitRequested(); }));
}

// The tray's menu works while the dialog is open: it does not open another.
void MainWindowTest::onlyOneSettingsDialog()
{
    makeWindow();
    m_window->show();
    auto* tray = m_window->findChild<TrayMenu*>();
    qsizetype open = 0;
    QTimer::singleShot(0, m_window, [&]{
        // Closes whatever is open, even if a second one got in the way.
        QTimer::singleShot(100, m_window, [&]{
            const auto dialogs = m_window->findChildren<SettingsDialog*>();
            open = dialogs.size();
            for (SettingsDialog* d : dialogs)
                d->reject();
        });
        emit tray->settingsRequested();
    });
    emit tray->settingsRequested();
    QCOMPARE(open, 1);

    // Once closed, it opens again.
    bool reopened = false;
    QTimer::singleShot(0, m_window, [&]{
        if (auto* d = m_window->findChild<SettingsDialog*>()) {
            reopened = true;
            d->reject();
        }
    });
    emit tray->settingsRequested();
    QVERIFY(reopened);
}

// The session ends, says why, and the level meter falls back to nothing.
void MainWindowTest::unpluggedMicrophoneShows()
{
    makeWindow();
    makeReady();
    m_app->setDictating(true);
    auto* meter = m_window->findChild<QProgressBar*>();
    emit m_source->levelChanged(0.5);
    QTRY_VERIFY(meter->value() > 50);

    m_source->unplug();
    QVERIFY(!m_app->isDictating());
    QVERIFY(!button("dictateButton")->isChecked());
    QCOMPARE(statusText(), QStringLiteral("The microphone was disconnected."));
    QTRY_COMPARE(meter->value(), 0);
}

// The preview lines up with the side of the toolbar the UI starts from, and
// shows a text in the direction of that text.
void MainWindowTest::previewFollowsTheDirection()
{
    const QRect toolbar(300, 50, 500, 30);   // wider than the preview gets
    const auto restore = qScopeGuard([]{ QGuiApplication::setLayoutDirection(Qt::LeftToRight); });
    for (const Qt::LayoutDirection ui : {Qt::LeftToRight, Qt::RightToLeft}) {
        QGuiApplication::setLayoutDirection(ui);
        TranscriptPreview preview;
        preview.showText(QStringLiteral("Hello there."), toolbar);
        QVERIFY(preview.width() < toolbar.width());
        if (ui == Qt::LeftToRight)
            QCOMPARE(preview.geometry().left(), toolbar.left());
        else
            QCOMPARE(preview.geometry().right(), toolbar.right());
        const auto* label = preview.findChild<QLabel*>();
        QCOMPARE(label->layoutDirection(), Qt::LeftToRight);
        preview.showText(QStringLiteral("\u0645\u0631\u062D\u0628\u0627."), toolbar);
        QCOMPARE(label->layoutDirection(), Qt::RightToLeft);
    }
}

QTEST_MAIN(MainWindowTest)
#include "tst_mainwindow.moc"
