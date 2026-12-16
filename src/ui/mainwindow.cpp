#include "mainwindow.h"
#include <QApplication>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QProgressDialog>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSize>
#include <QSoundEffect>
#include <QTimer>
#include <QTranslator>
#include <QVBoxLayout>
#include "appcontroller.h"
#include "audiocapture.h"
#include "edgedock.h"
#include "globalhotkey.h"
#include "languages.h"
#include "launchonstartup.h"
#include "levelmeter.h"
#include "modelmanager.h"
#include "modelprovisioner.h"
#include "settingsdialog.h"
#include "theme.h"
#include "transcriptpreview.h"
#include "traymenu.h"
#include "uitranslator.h"
#include "whisperengine.h"
#include "windowdragresize.h"
#ifdef Q_OS_MACOS
#  include "macos_utils.h"
#endif

// Colours are Theme tokens (theme.h), filled in by Theme::css().
static const char* BASE_STYLE = R"(
QWidget {
    background: @background;
    color: @text;
    font-family: "Segoe UI", "Helvetica Neue", Arial, sans-serif;
    font-size: 11px;
}
QProgressBar {
    border: 1px solid @accent;
    border-radius: 3px;
    background: @overlay;
    text-align: center;
    color: @accent;
    font-size: 9px;
}
QProgressBar::chunk {
    background: @accent;
    border-radius: 2px;
}
QToolTip {
    background: @surface;
    color: @accent;
    border: 1px solid @accent;
    padding: 3px 6px;
}
)";


// ─────────────────────────────────────────────────────────────
//  MainWindow
// ─────────────────────────────────────────────────────────────
MainWindow::MainWindow(const AppSettings& initial, QTranslator* startupTranslator,
                       QWidget* parent)
    : QWidget(parent)
    , m_store(AppSettings::openStore())
{
    // Adopt any translator already installed at startup so installLanguage()
    // can remove it when the user later switches languages (e.g. back to English).
    if (startupTranslator) {
        m_translator = startupTranslator;
        m_translator->setParent(this);   // transfer ownership from QApplication
    }

    initPipeline(initial);

    applyWindowFlags();
    setAttribute(Qt::WA_TranslucentBackground, false);
    setStyleSheet(Theme::css(BASE_STYLE));
    setWindowTitle(tr("TrackType"));
    setWindowOpacity(settings().windowOpacity);

    m_clickSound = new QSoundEffect(this);
    m_clickSound->setSource(QUrl("qrc:/sounds/click-noise.wav"));

    buildUi();
    m_preview = new TranscriptPreview(this);
    m_tray = new TrayMenu(this);
    connectTray();

    m_edgeDock = new EdgeDock(this);
    auto* dragResize = new WindowDragResize(this, m_titleBar, [this](QPoint pos){
        return m_edgeDock->constrainDrag(pos);
    });
    connect(dragResize, &WindowDragResize::released, this, &MainWindow::saveWindowPosition);
    restoreWindowPosition();

    connectApp();
    setSttStatus(SttState::Busy, tr("Starting speech recognition…"));
    retranslateUi();   // texts that follow state: tooltips, tray items
    registerHotkey();

    // If launch-on-startup is enabled, make sure the OS registration still
    // exists and points at the current executable (self-heals after updates).
    syncLaunchOnStartup();

    // Find or download the model once the event loop is running, so the
    // window is up before any download dialog appears.
    QTimer::singleShot(0, m_app, &AppController::start);
}

MainWindow::~MainWindow()
{
    // Before the parts it borrows (the injector above all, a member).
    delete m_app;
    m_app = nullptr;
}

const AppSettings& MainWindow::settings() const
{
    return m_app->settings();
}

// The pipeline: microphone → recognizer → focused window, plus the model
// files, all driven by AppController.  The microphone is opened only while
// dictating, not at launch.
void MainWindow::initPipeline(const AppSettings& initial)
{
    m_audio = new AudioCapture(this);
    auto* stt    = new WhisperSttEngine(this);
    auto* models = new ModelProvisioner(ModelManager::modelsDir(), this);
    m_app = new AppController(m_audio, stt, &m_injector, models, initial, this);
}

void MainWindow::connectApp()
{
    DictationController* dictation = m_app->dictation();

    connect(m_audio, &AudioCapture::levelChanged, m_levelMeter, &LevelMeter::setLevel);

    connect(dictation, &DictationController::statusChanged,
            this, &MainWindow::onDictationStatus);
    connect(dictation, &DictationController::errorOccurred, this, [this](const QString& msg){
        setSttStatus(SttState::Error, msg);
    });
    connect(dictation, &DictationController::previewChanged, this, [this](const QString& text){
        if (text.isEmpty())
            m_preview->hide();
        else
            m_preview->showText(text, frameGeometry());   // near the toolbar
    });
    connect(dictation, &DictationController::undoAvailableChanged,
            this, &MainWindow::updateDictationUi);

    connect(m_app, &AppController::cue, this, [this]{ m_clickSound->play(); });

    connect(m_app, &AppController::modelDownloadStarted, this, [this]{
        setSttStatus(SttState::Busy, tr("Downloading speech model…"));
        showDownloadDialog();
        updateDictationUi();
    });
    connect(m_app, &AppController::modelDownloadProgress,
            this, [this](qint64 received, qint64 total){
        if (!m_downloadDialog)
            return;
        if (total > 0) {
            m_downloadDialog->setMaximum(100);
            m_downloadDialog->setValue(int((received * 100) / total));
        } else {
            m_downloadDialog->setMaximum(0);   // unknown length → busy indicator
        }
    });
    connect(m_app, &AppController::modelLoading, this, [this]{
        closeDownloadDialog();
        setSttStatus(SttState::Busy, tr("Loading speech model…"));
    });
    connect(m_app, &AppController::modelDownloadFailed, this, [this](const QString& error){
        closeDownloadDialog();
        setSttStatus(SttState::Error, tr("No speech model"));
        updateDictationUi();
        QMessageBox::warning(this, tr("TrackType"),
            tr("Could not download the speech recognition model:\n%1\n\n"
               "Dictation will be unavailable until it is downloaded.")
                .arg(error));
    });
}

void MainWindow::connectTray()
{
    connect(m_tray, &TrayMenu::showHideRequested, this, [this]{
        setVisible(!isVisible());
        if (isVisible()) raise();
    });
    connect(m_tray, &TrayMenu::iconActivated, this, &MainWindow::toggleVisible);
    connect(m_tray, &TrayMenu::dictateRequested, this, [this]{
        requestDictating(!m_app->dictation()->isDictating());
    });
    connect(m_tray, &TrayMenu::pauseRequested,
            m_app->dictation(), &DictationController::togglePause);
    connect(m_tray, &TrayMenu::undoRequested,
            m_app->dictation(), &DictationController::undoLastInjection);
    connect(m_tray, &TrayMenu::settingsRequested, this, &MainWindow::onSettingsClicked);
    connect(m_tray, &TrayMenu::quitRequested, qApp, &QApplication::quit);
}

// Frameless tool window, optionally always on top.  Also re-run when that
// setting changes: setWindowFlags() recreates the native window, which loses
// the macOS behaviour below.
void MainWindow::applyWindowFlags()
{
    Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint | Qt::Tool;
    if (settings().alwaysOnTop) flags |= Qt::WindowStaysOnTopHint;
    setWindowFlags(flags);
    // On macOS, Qt::Tool creates an NSPanel that hides when another app becomes
    // active (hidesOnDeactivation = true by default).  This attribute disables
    // that behaviour so the toolbar stays visible regardless of focus.
    setAttribute(Qt::WA_MacAlwaysShowToolWindow);
#ifdef Q_OS_MACOS
    // Keep the window visible during Mission Control / Exposé and on all Spaces.
    // Must be called after setWindowFlags (which can recreate the native handle).
    applyMacOSWindowBehavior(winId());
#endif
}

// The controls that follow the dictation session: the Dictate button and the
// tray's Start/Stop, Pause/Resume and Undo items.  All read DictationController,
// and this runs whenever its state or the language changes, so they can never
// disagree with it or with each other.
void MainWindow::updateDictationUi()
{
    const DictationController* d = m_app->dictation();
    const bool ready     = d->isReady();
    const bool dictating = d->isDictating();

    m_dictateBtn->setEnabled(ready);
    // Safe: the button drives dictation through clicked(), which setChecked()
    // does not emit.
    m_dictateBtn->setChecked(dictating);
    m_dictateBtn->setToolTip(!ready ? (m_app->modelMissing() ? tr("No speech model")
                                                             : tr("Loading speech model…"))
                             : dictating ? tr("Stop dictation")
                                         : tr("Start dictation"));

    m_tray->setDictationState(ready, dictating, d->isPaused(), d->canUndo());
}

QString MainWindow::exitButtonToolTip() const
{
    return settings().xMinimizesApp ? tr("Hide to tray (right-click tray icon to quit)")
                                    : tr("Close application");
}

void MainWindow::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setSpacing(0);
    root->setContentsMargins(0, 0, 0, 0);

    // ── Title bar ─────────────────────────────────────────────
    m_titleBar = new QWidget;
    m_titleBar->setObjectName("titleBar");
    m_titleBar->setFixedHeight(30);
    m_titleBar->setStyleSheet(Theme::css(
        "#titleBar { background: @surface; border-bottom: 2px solid @accent; }"
        "QLabel    { color: @accent; font-weight: bold; font-size: 12px;"
        "            background: transparent; border: none; }"
    ));
    auto* tbLayout = new QHBoxLayout(m_titleBar);
    tbLayout->setContentsMargins(8, 0, 4, 0);
    tbLayout->setSpacing(4);

    m_titleIcon = new QLabel;
    m_titleIcon->setPixmap(QIcon(":/icons/app.svg").pixmap(16, 16));
    m_titleIcon->setFixedSize(20, 20);
    m_titleIcon->setAlignment(Qt::AlignCenter);
    tbLayout->addWidget(m_titleIcon);

    m_titleLabel = new QLabel(tr("TrackType"));
    m_titleLabel->setMinimumWidth(0);  // let it clip rather than force window wider
    tbLayout->addWidget(m_titleLabel);
    tbLayout->addStretch(1);  // always pushes the action buttons to the right

    // Primary "Dictate" toggle — starts/stops the capture → STT → inject
    // pipeline.  The checkable button swaps the mic icon via QIcon On/Off states.
    QIcon micIcon;
    micIcon.addFile(":/icons/mic_off.svg", QSize(18, 18), QIcon::Normal, QIcon::Off);
    micIcon.addFile(":/icons/mic_on.svg",  QSize(18, 18), QIcon::Normal, QIcon::On);
    m_dictateBtn = new QPushButton;
    m_dictateBtn->setCheckable(true);
    m_dictateBtn->setIcon(micIcon);
    m_dictateBtn->setIconSize(QSize(18, 18));
    m_dictateBtn->setFixedSize(28, 24);
    m_dictateBtn->setEnabled(false);   // enabled once the speech model is ready
    m_dictateBtn->setStyleSheet(Theme::css(
        "QPushButton { background:@button; border:1px solid @accent; border-radius:3px; }"
        "QPushButton:hover { background:@button-hover; }"
        "QPushButton:checked { background:@accent-dim; }"
        "QPushButton:disabled { border:1px solid @border; }"
    ));
    // clicked() carries the state the user asked for; updateDictationUi()
    // then shows the state the session actually reached.
    connect(m_dictateBtn, &QPushButton::clicked, this, &MainWindow::requestDictating);
    tbLayout->addWidget(m_dictateBtn);

    // STT status indicator — a small coloured dot with a tooltip carrying the
    // current state (model/microphone status surfaced in the toolbar).
    m_statusDot = new QLabel;
    m_statusDot->setFixedSize(10, 10);
    tbLayout->addWidget(m_statusDot);

    // Microphone input-level meter — uses the app-wide orange QProgressBar
    // style (BASE_STYLE).
    m_levelMeter = new LevelMeter;
    tbLayout->addWidget(m_levelMeter);

    // Settings button
    m_settingsBtn = new QPushButton;
    m_settingsBtn->setIcon(QIcon(":/icons/settings.svg"));
    m_settingsBtn->setIconSize(QSize(16, 16));
    m_settingsBtn->setFixedSize(22, 22);
    m_settingsBtn->setToolTip(tr("Settings"));
    m_settingsBtn->setStyleSheet(Theme::css(
        "QPushButton { background:@button; color:@glyph; border:1px solid @border; border-radius:3px; font-size:14px; }"
        "QPushButton:hover { background:@button-hover; color:@accent; border:1px solid @accent; }"
        "QPushButton:pressed { background:@button-pressed; }"
    ));
    connect(m_settingsBtn, &QPushButton::clicked, this, &MainWindow::onSettingsClicked);
    tbLayout->addWidget(m_settingsBtn);

    // Close/hide button
    m_exitBtn = new QPushButton;
    m_exitBtn->setIcon(QIcon(":/icons/close.svg"));
    m_exitBtn->setIconSize(QSize(14, 14));
    m_exitBtn->setFixedSize(22, 22);
    m_exitBtn->setStyleSheet(Theme::css(
        "QPushButton { background:@button; color:@glyph; border:1px solid @border; border-radius:3px; font-size:12px; }"
        "QPushButton:hover { background:@danger; color:@text; border:1px solid @danger; }"
        "QPushButton:pressed { background:@danger-pressed; }"
    ));
    connect(m_exitBtn, &QPushButton::clicked, this, &MainWindow::onExitClicked);
    tbLayout->addWidget(m_exitBtn);

    root->addWidget(m_titleBar);

    adjustSize();
}

// The cancelable download progress dialog.  Reused (and reset) when a
// download replaces another.
void MainWindow::showDownloadDialog()
{
    if (!m_downloadDialog) {
        m_downloadDialog = new QProgressDialog(
            tr("Downloading speech recognition model…"), tr("Cancel"), 0, 100, this);
        m_downloadDialog->setWindowTitle(tr("TrackType"));
        m_downloadDialog->setWindowModality(Qt::WindowModal);
        m_downloadDialog->setMinimumDuration(0);
        m_downloadDialog->setAutoClose(false);
        m_downloadDialog->setAutoReset(false);
        m_downloadDialog->setStyleSheet(Theme::primaryButtonCss());
        connect(m_downloadDialog, &QProgressDialog::canceled,
                m_app, &AppController::cancelModelDownload);
    }
    m_downloadDialog->setMaximum(100);
    m_downloadDialog->setValue(0);
}

void MainWindow::closeDownloadDialog()
{
    if (!m_downloadDialog)
        return;
    // QProgressDialog emits canceled() when closed; that is not the user's.
    m_downloadDialog->disconnect(m_app);
    m_downloadDialog->close();
    m_downloadDialog->deleteLater();
    m_downloadDialog = nullptr;
}

void MainWindow::setSttStatus(SttState state, const QString& text)
{
    const char* color = Theme::StatusIdle;
    switch (state) {
        case SttState::Idle:         color = Theme::StatusIdle;         break;  // grey
        case SttState::Busy:         color = Theme::Accent;             break;  // orange
        case SttState::Listening:    color = Theme::StatusListening;    break;  // green
        case SttState::Transcribing: color = Theme::StatusTranscribing; break;  // blue
        case SttState::Injecting:    color = Theme::Accent;             break;  // orange
        case SttState::Paused:       color = Theme::StatusPaused;       break;  // amber
        case SttState::Error:        color = Theme::Danger;             break;  // red
    }
    m_statusDot->setStyleSheet(
        QStringLiteral("background:%1; border-radius:5px;").arg(QLatin1String(color)));
    m_statusDot->setToolTip(text);

    m_tray->setStatus(text);
    if (state == SttState::Error)
        m_tray->showMessage(tr("TrackType"), text, QSystemTrayIcon::Warning, 4000);
}

// Map the dictation session's status onto the status dot and the controls.
void MainWindow::onDictationStatus(DictationController::Status status)
{
    using Status = DictationController::Status;
    switch (status) {
    case Status::Unavailable:
        break;   // AppController's model signals show loading/downloading
    case Status::NoModel:
        break;   // errorOccurred(), right after this, shows why
    case Status::Ready:        setSttStatus(SttState::Idle,         tr("Ready to dictate"));     break;
    case Status::Listening:    setSttStatus(SttState::Listening,    tr("Listening"));            break;
    case Status::Transcribing: setSttStatus(SttState::Transcribing, tr("Transcribing…"));        break;
    case Status::Injecting:    setSttStatus(SttState::Injecting,    tr("Injecting…"));           break;
    case Status::Paused:       setSttStatus(SttState::Paused,       tr("Paused (engine warm)")); break;
    }
    updateDictationUi();
}

void MainWindow::requestDictating(bool on)
{
    m_app->setDictating(on);
    updateDictationUi();   // e.g. un-check the button after a failed start
}

void MainWindow::registerHotkey()
{
    if (!m_hotkey) {
        m_hotkey = new GlobalHotkey(this);
        connect(m_hotkey, &GlobalHotkey::pressed,  m_app, &AppController::hotkeyPressed);
        connect(m_hotkey, &GlobalHotkey::released, m_app, &AppController::hotkeyReleased);
        // A press or release can change the session; show it.
        connect(m_hotkey, &GlobalHotkey::pressed,  this, &MainWindow::updateDictationUi);
        connect(m_hotkey, &GlobalHotkey::released, this, &MainWindow::updateDictationUi);
    }
    m_hotkey->setShortcut(QKeySequence(settings().hotkey));
}

void MainWindow::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), QColor(Theme::Background));
    p.setPen(QPen(QColor(Theme::Accent), 2));   // orange border
    p.drawRect(rect().adjusted(1,1,-1,-1));
}

void MainWindow::closeEvent(QCloseEvent* ev)
{
    if (settings().xMinimizesApp) {
        ev->ignore();
        hide();
    } else {
        ev->accept();
    }
}

void MainWindow::changeEvent(QEvent* ev)
{
    if (ev->type() == QEvent::WindowStateChange && isMinimized()) {
        hide();
    }
    QWidget::changeEvent(ev);
}

void MainWindow::showEvent(QShowEvent* ev)
{
    QWidget::showEvent(ev);
    // Restored from the tray (or any show): never appear half slid away.
    if (m_edgeDock)
        m_edgeDock->showFully();
}

// ─── Slots ────────────────────────────────────────────────────────────────
void MainWindow::onSettingsClicked()
{
    SettingsDialog dlg(settings(), m_translator, this);
    if (dlg.exec() == QDialog::Accepted) {
        applySettings(dlg.settings());
    }
}

void MainWindow::syncLaunchOnStartup()
{
    // Only re-assert when enabled; disabling is handled in applySettings so we
    // never touch the OS registration on launch for users who opted out.
    if (settings().launchOnStartup)
        LaunchOnStartup::set(true);
}

// ─────────────────────────────────────────────────────────────────────────────

void MainWindow::applySettings(const AppSettings& requested)
{
    const AppSettings old = settings();
    m_app->applySettings(requested);   // normalizes, and applies the pipeline's part
    const AppSettings& s = settings();
    s.save(*m_store);

    if (s.windowOpacity != old.windowOpacity)
        setWindowOpacity(s.windowOpacity);

    if (s.alwaysOnTop != old.alwaysOnTop) {
        // setWindowFlags() hides the window: show it again only if it was
        // showing (Settings may have been opened from the tray while hidden).
        const bool wasVisible = isVisible();
        applyWindowFlags();
        if (wasVisible)
            show();
    }

    if (s.language != old.language)
        installLanguage(s.language);   // also calls retranslateUi
    else if (s.xMinimizesApp != old.xMinimizesApp)
        m_exitBtn->setToolTip(exitButtonToolTip());

    // Reconcile unconditionally: the registry/autostart entry must match the
    // setting even when it is unchanged here but was lost externally, never
    // written by an older build, or points at a stale executable path.
    LaunchOnStartup::set(s.launchOnStartup);

    // Push-to-talk is read at each press; only the key needs registering.
    if (s.hotkey != old.hotkey)
        registerHotkey();

    // setLock() moves the window to the edge, so only when the lock changed.
    if (s.edgeLock != old.edgeLock || s.edgeHide != old.edgeHide)
        m_edgeDock->setLock(s.edgeLock, s.edgeHide);
}

void MainWindow::onExitClicked()
{
    if (settings().xMinimizesApp) {
        hide();
        m_tray->showMessage(tr("TrackType"),
            tr("Running in the system tray. Right-click the tray icon to quit."),
            QSystemTrayIcon::Information, 2000);
    } else {
        qApp->quit();
    }
}

void MainWindow::toggleVisible()
{
    setVisible(!isVisible());
    if (isVisible()) { raise(); activateWindow(); }
}

void MainWindow::saveWindowPosition()
{
    WindowState state;
    state.position = pos();
    state.save(*m_store);
}

void MainWindow::restoreWindowPosition()
{
    // The saved position, if it is still on a screen (monitors can be unplugged
    // or rearranged); otherwise the top-right of the primary screen.
    const WindowState state = WindowState::load(*m_store);
    if (state.position && QGuiApplication::screenAt(*state.position)) {
        move(*state.position);
    } else {
        const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
        move(screen.right() - width() - 20, screen.top() + 40);
    }
    m_edgeDock->setLock(settings().edgeLock, settings().edgeHide);
}

// ─── Translation ──────────────────────────────────────────────────────────────
void MainWindow::installLanguage(const QString& lang)
{
    if (m_translator) {
        qApp->removeTranslator(m_translator);
        delete m_translator;
        m_translator = nullptr;
    }

    if (lang != Languages::kSourceUiLanguage) {
        m_translator = loadUiTranslator(lang, this);
        if (m_translator)
            qApp->installTranslator(m_translator);
    }

    retranslateUi();
}

void MainWindow::retranslateUi()
{
    setWindowTitle(tr("TrackType"));
    m_titleLabel->setText(tr("TrackType"));
    m_settingsBtn->setToolTip(tr("Settings"));
    m_exitBtn->setToolTip(exitButtonToolTip());
    m_tray->retranslateUi();
    updateDictationUi();
}
