#include "mainwindow.h"
#include <QApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QCursor>
#include <QPainter>
#include <QScreen>
#include <QGuiApplication>
#include <QToolTip>
#include <QAction>
#include <QMessageBox>
#include <QFont>
#include <QIcon>
#include <QSize>
#include "languages.h"
#include "uitranslator.h"
#include "audiocapture.h"
#include "levelmeter.h"
#include "whisperengine.h"
#include "modelmanager.h"
#include "modelprovisioner.h"
#include "globalhotkey.h"
#include "transcriptpreview.h"
#include "settingsdialog.h"
#include "launchonstartup.h"
#include "edgedock.h"
#include "textinjector.h"
#include "theme.h"
#include <QProgressDialog>
#include <QKeySequence>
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
MainWindow::MainWindow(const AppSettings& settings, QTranslator* startupTranslator,
                       QWidget* parent)
    : QWidget(parent)
    , m_settings(settings)
{
    // Adopt any translator already installed at startup so installLanguage()
    // can remove it when the user later switches languages (e.g. back to English).
    if (startupTranslator) {
        m_translator = startupTranslator;
        m_translator->setParent(this);   // transfer ownership from QApplication
    }

    applyWindowFlags();
    setAttribute(Qt::WA_TranslucentBackground, false);
    setStyleSheet(Theme::css(BASE_STYLE));
    setWindowTitle(tr("TrackType"));
    setWindowOpacity(m_settings.windowOpacity);

    m_clickSound = new QSoundEffect(this);
    m_clickSound->setSource(QUrl("qrc:/sounds/click-noise.wav"));

    buildUi();
    buildTray();
    updateDictationUi();
    m_edgeDock = new EdgeDock(this);
    restoreWindowPosition();
    initAudio();
    initStt();
    setupHotkey();

    // If launch-on-startup is enabled, make sure the OS registration still
    // exists and points at the current executable (self-heals after updates).
    syncLaunchOnStartup();
}

// Frameless tool window, optionally always on top.  Also re-run when that
// setting changes: setWindowFlags() recreates the native window, which loses
// the macOS behaviour below.
void MainWindow::applyWindowFlags()
{
    Qt::WindowFlags flags = Qt::Window | Qt::FramelessWindowHint | Qt::Tool;
    if (m_settings.alwaysOnTop) flags |= Qt::WindowStaysOnTopHint;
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
    const bool ready     = m_dictation && m_dictation->isReady();
    const bool dictating = m_dictation && m_dictation->isDictating();
    const bool paused    = m_dictation && m_dictation->isPaused();

    if (m_dictateBtn) {
        m_dictateBtn->setEnabled(ready);
        // Safe: the button drives dictation through clicked(), which
        // setChecked() does not emit.
        m_dictateBtn->setChecked(dictating);
        const bool noModel = m_modelDownloadFailed
            || (m_dictation && m_dictation->status() == DictationController::Status::NoModel);
        m_dictateBtn->setToolTip(!ready     ? (noModel ? tr("No speech model")
                                                       : tr("Loading speech model…"))
                                 : dictating ? tr("Stop dictation")
                                             : tr("Start dictation"));
    }
    if (m_dictateAct) {
        m_dictateAct->setEnabled(ready);
        m_dictateAct->setText(dictating ? tr("Stop Dictation") : tr("Start Dictation"));
    }
    if (m_pauseAct) {
        m_pauseAct->setEnabled(dictating);   // only meaningful while dictating
        m_pauseAct->setText(paused ? tr("Resume Injecting") : tr("Pause Injecting"));
    }
    if (m_undoAct)
        m_undoAct->setEnabled(m_dictation && m_dictation->canUndo());
}

QString MainWindow::exitButtonToolTip() const
{
    return m_settings.xMinimizesApp ? tr("Hide to tray (right-click tray icon to quit)")
                                    : tr("Close application");
}

void MainWindow::buildUi()
{
    setMouseTracking(true);   // needed for cursor updates without a button held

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
    connect(m_dictateBtn, &QPushButton::clicked, this, &MainWindow::setDictating);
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
    m_exitBtn->setToolTip(exitButtonToolTip());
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

void MainWindow::buildTray()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;

    m_tray = new QSystemTrayIcon(QIcon(":/icons/app.svg"), this);
    m_tray->setToolTip(tr("TrackType"));

    m_trayMenu = new QMenu(this);
    m_trayMenu->setStyleSheet(Theme::css(
        "QMenu { background:@background; color:@text; border:1px solid @accent; }"
        "QMenu::item:selected { background:@accent; color:@surface; }"
    ));
    m_showAct = m_trayMenu->addAction(tr("Show / Hide"));
    m_trayMenu->addSeparator();
    m_dictateAct = m_trayMenu->addAction(QString());   // text/state: updateDictationUi()
    m_pauseAct = m_trayMenu->addAction(QString());
    m_undoAct = m_trayMenu->addAction(tr("Undo Last Injection"));
    m_trayMenu->addSeparator();
    m_settingsAct = m_trayMenu->addAction(tr("Settings…"));
    m_quitAct = m_trayMenu->addAction(tr("Quit TrackType"));

    connect(m_showAct, &QAction::triggered, this, [this](){
        setVisible(!isVisible());
        if (isVisible()) raise();
    });
    // m_dictation is created after the tray (initStt), before any event runs.
    connect(m_dictateAct, &QAction::triggered, this, [this](){
        setDictating(!m_dictation->isDictating());
    });
    connect(m_pauseAct, &QAction::triggered, this, [this](){ m_dictation->togglePause(); });
    connect(m_undoAct,  &QAction::triggered, this, [this](){ m_dictation->undoLastInjection(); });
    connect(m_settingsAct, &QAction::triggered, this, &MainWindow::onSettingsClicked);
    connect(m_quitAct, &QAction::triggered, qApp, &QApplication::quit);
    connect(m_tray, &QSystemTrayIcon::activated, this, &MainWindow::onTrayActivated);

    m_tray->setContextMenu(m_trayMenu);
    m_tray->show();
}

void MainWindow::initAudio()
{
    // The microphone is opened only while dictating (toggled on), not at launch.
    m_audio = new AudioCapture(this);
    m_audio->setInputDevice(m_settings.inputDevice);
    if (m_levelMeter)
        connect(m_audio, &AudioCapture::levelChanged,
                m_levelMeter, &LevelMeter::setLevel);
    // Microphone errors reach the UI through DictationController.
}

void MainWindow::initStt()
{
    m_preview = new TranscriptPreview(this);

    m_stt = new WhisperSttEngine(this);
    m_stt->setLanguage(m_settings.sttLanguage);

    // The session: microphone → recognizer → focused window.
    m_dictation = new DictationController(m_audio, m_stt, &m_injector, this);
    connect(m_dictation, &DictationController::statusChanged,
            this, &MainWindow::onDictationStatus);
    connect(m_dictation, &DictationController::errorOccurred, this, [this](const QString& msg){
        setSttStatus(SttState::Error, msg);
    });
    connect(m_dictation, &DictationController::previewChanged, this, [this](const QString& text){
        if (text.isEmpty())
            m_preview->hide();
        else
            m_preview->showText(text, frameGeometry());   // near the toolbar
    });
    connect(m_dictation, &DictationController::undoAvailableChanged,
            this, &MainWindow::updateDictationUi);

    applyInjectionSettings();
    setSttStatus(SttState::Busy, tr("Starting speech recognition…"));

    initModels();
    // Defer the model check/download until the event loop is running so the main
    // window is visible before any modal download dialog appears.
    QTimer::singleShot(0, this, [this]{ ensureModelThenStart(); });
}

// Load the model chosen in Settings, downloading it first if needed.  Also
// run when that setting changes: a download still running for the previous
// choice is dropped.
void MainWindow::ensureModelThenStart()
{
    m_modelDownloadFailed = false;
    updateDictationUi();
    m_models->provision(ModelManager::modelInfo(m_settings.sttModel));
}

void MainWindow::initModels()
{
    m_models = new ModelProvisioner(ModelManager::modelsDir(), this);

    connect(m_models, &ModelProvisioner::downloadStarted, this, [this]{
        setSttStatus(SttState::Busy, tr("Downloading speech model…"));
        showDownloadDialog();
    });
    connect(m_models, &ModelProvisioner::progress, this, [this](qint64 received, qint64 total){
        if (!m_downloadDialog)
            return;
        if (total > 0) {
            m_downloadDialog->setMaximum(100);
            m_downloadDialog->setValue(int((received * 100) / total));
        } else {
            m_downloadDialog->setMaximum(0);   // unknown length → busy indicator
        }
    });
    connect(m_models, &ModelProvisioner::ready, this, [this](const QString& path){
        closeDownloadDialog();
        setSttStatus(SttState::Busy, tr("Loading speech model…"));
        m_dictation->loadModel(path);
    });
    connect(m_models, &ModelProvisioner::failed, this, [this](const QString& error){
        closeDownloadDialog();
        m_modelDownloadFailed = true;
        updateDictationUi();
        setSttStatus(SttState::Error, tr("No speech model"));
        QMessageBox::warning(this, tr("TrackType"),
            tr("Could not download the speech recognition model:\n%1\n\n"
               "Dictation will be unavailable until it is downloaded.")
                .arg(error));
    });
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
                m_models, &ModelProvisioner::cancel);
    }
    m_downloadDialog->setMaximum(100);
    m_downloadDialog->setValue(0);
}

void MainWindow::closeDownloadDialog()
{
    if (!m_downloadDialog)
        return;
    // QProgressDialog emits canceled() when closed; that is not the user's.
    m_downloadDialog->disconnect(m_models);
    m_downloadDialog->close();
    m_downloadDialog->deleteLater();
    m_downloadDialog = nullptr;
}

void MainWindow::setSttStatus(SttState state, const QString& text)
{
    if (m_statusDot) {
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
    }
    if (m_tray) {
        m_tray->setToolTip(tr("TrackType — %1").arg(text));
        if (state == SttState::Error)
            m_tray->showMessage(tr("TrackType"), text,
                                QSystemTrayIcon::Warning, 4000);
    }
}

// Map the dictation session's status onto the status dot and the controls.
void MainWindow::onDictationStatus(DictationController::Status status)
{
    using Status = DictationController::Status;
    switch (status) {
    case Status::Unavailable:
        break;   // ensureModelThenStart() shows the loading/downloading status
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

void MainWindow::applyInjectionSettings()
{
    m_injector.setMode(
        m_settings.injectionMode == InjectionMode::ClipboardPaste
            ? TextInjector::Mode::ClipboardPaste
            : TextInjector::Mode::Type);
    // A live partial is retracted with Backspace, so typing partials needs
    // keystroke mode.
    m_dictation->setInjectPartials(m_settings.injectPartials
                                   && m_settings.injectionMode == InjectionMode::Type);
    m_dictation->setAutoFormat(m_settings.autoFormat);
    m_dictation->setCommands(m_settings.commands);
}

void MainWindow::setDictating(bool on)
{
    if (on != m_dictation->isDictating()) {
        if (on)
            m_dictation->start();
        else
            m_dictation->stop();
        if (m_dictation->isDictating() == on)
            playCue();   // not when the microphone failed to open
    }
    updateDictationUi();   // e.g. un-check the button after a failed start
}

void MainWindow::setupHotkey()
{
    if (!m_hotkey) {
        m_hotkey = new GlobalHotkey(this);
        connect(m_hotkey, &GlobalHotkey::pressed,  this, &MainWindow::onHotkeyPressed);
        connect(m_hotkey, &GlobalHotkey::released, this, &MainWindow::onHotkeyReleased);
    }
    m_hotkey->setShortcut(QKeySequence(m_settings.hotkey));
}

void MainWindow::onHotkeyPressed()
{
    if (!m_dictation->isReady())
        return;
    if (m_settings.hotkeyPushToTalk)
        setDictating(true);                          // start while held
    else
        setDictating(!m_dictation->isDictating());   // press toggles
}

void MainWindow::onHotkeyReleased()
{
    // Only push-to-talk reacts to release (toggle ignores it; on Windows the
    // release fires immediately, so PTT there behaves like toggle).
    if (m_settings.hotkeyPushToTalk)
        setDictating(false);
}

void MainWindow::playCue()
{
    if (m_settings.audioFeedback && m_clickSound)
        m_clickSound->play();
}

// ─── Resize / drag the frameless window ──────────────────────────────────

MainWindow::ResizeEdge MainWindow::edgeAt(QPoint p) const
{
    const QRect  r = rect();
    const int    m = RESIZE_MARGIN;
    const bool onL = p.x() <= m;
    const bool onR = p.x() >= r.width()  - m;
    const bool onT = p.y() <= m;
    const bool onB = p.y() >= r.height() - m;
    if (onT && onL) return ResizeEdge::TopLeft;
    if (onT && onR) return ResizeEdge::TopRight;
    if (onB && onL) return ResizeEdge::BottomLeft;
    if (onB && onR) return ResizeEdge::BottomRight;
    if (onL)        return ResizeEdge::Left;
    if (onR)        return ResizeEdge::Right;
    if (onT)        return ResizeEdge::Top;
    if (onB)        return ResizeEdge::Bottom;
    return ResizeEdge::None;
}

Qt::CursorShape MainWindow::cursorForEdge(ResizeEdge e)
{
    switch (e) {
        case ResizeEdge::Left:  case ResizeEdge::Right:        return Qt::SizeHorCursor;
        case ResizeEdge::Top:   case ResizeEdge::Bottom:       return Qt::SizeVerCursor;
        case ResizeEdge::TopLeft: case ResizeEdge::BottomRight:return Qt::SizeFDiagCursor;
        case ResizeEdge::TopRight:case ResizeEdge::BottomLeft: return Qt::SizeBDiagCursor;
        default:                                               return Qt::ArrowCursor;
    }
}

void MainWindow::mousePressEvent(QMouseEvent* ev)
{
    if (ev->button() != Qt::LeftButton) return;

    const ResizeEdge edge = edgeAt(ev->pos());
    if (edge != ResizeEdge::None) {
        m_resizeEdge  = edge;
        m_resizeStart = ev->globalPosition().toPoint();
        m_resizeGeo   = frameGeometry();
        return;
    }

    if (m_titleBar && m_titleBar->geometry().contains(ev->pos())) {
        m_dragging   = true;
        m_dragOffset = ev->globalPosition().toPoint() - frameGeometry().topLeft();
    }
}

void MainWindow::mouseMoveEvent(QMouseEvent* ev)
{
    if (m_resizeEdge != ResizeEdge::None) {
        const QPoint delta = ev->globalPosition().toPoint() - m_resizeStart;
        QRect geo = m_resizeGeo;
        switch (m_resizeEdge) {
            case ResizeEdge::Left:        geo.setLeft(geo.left()   + delta.x()); break;
            case ResizeEdge::Right:       geo.setRight(geo.right() + delta.x()); break;
            case ResizeEdge::Top:         geo.setTop(geo.top()     + delta.y()); break;
            case ResizeEdge::Bottom:      geo.setBottom(geo.bottom()+ delta.y());break;
            case ResizeEdge::TopLeft:     geo.setTopLeft(geo.topLeft()         + delta); break;
            case ResizeEdge::TopRight:    geo.setTopRight(geo.topRight()       + delta); break;
            case ResizeEdge::BottomLeft:  geo.setBottomLeft(geo.bottomLeft()   + delta); break;
            case ResizeEdge::BottomRight: geo.setBottomRight(geo.bottomRight() + delta); break;
            default: break;
        }
        setGeometry(geo.normalized());
        return;
    }

    if (m_dragging) {
        move(m_edgeDock->constrainDrag(ev->globalPosition().toPoint() - m_dragOffset));
        return;
    }

    // Hover — update cursor to hint at available resize edges
    setCursor(cursorForEdge(edgeAt(ev->pos())));
}

void MainWindow::mouseReleaseEvent(QMouseEvent*)
{
    m_resizeEdge = ResizeEdge::None;
    m_dragging   = false;
    saveWindowPosition();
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
    if (m_settings.xMinimizesApp) {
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
    SettingsDialog dlg(m_settings, m_translator, this);
    if (dlg.exec() == QDialog::Accepted) {
        applySettings(dlg.settings());
    }
}

void MainWindow::syncLaunchOnStartup()
{
    // Only re-assert when enabled; disabling is handled in applySettings so we
    // never touch the OS registration on launch for users who opted out.
    if (m_settings.launchOnStartup)
        LaunchOnStartup::set(true);
}

// ─────────────────────────────────────────────────────────────────────────────

void MainWindow::applySettings(const AppSettings& s)
{
    const QString oldLanguage    = m_settings.language;
    const QString oldSttModel    = m_settings.sttModel;
    const QString oldSttLanguage = m_settings.sttLanguage;
    m_settings = s;

    setWindowOpacity(s.windowOpacity);
    applyWindowFlags();
    show();   // setWindowFlags() hides the window

    if (s.language != oldLanguage)
        installLanguage(s.language);  // also calls retranslateUi

    if (m_exitBtn) m_exitBtn->setToolTip(exitButtonToolTip());

    s.save(*m_store);

    // Reconcile unconditionally: the registry/autostart entry must match the
    // setting even when it is unchanged here but was lost externally, never
    // written by an older build, or points at a stale executable path.
    LaunchOnStartup::set(s.launchOnStartup);

    // Switch to the chosen microphone.  If dictating, capture restarts on it;
    // otherwise it is used at the next start (the mic stays closed when idle).
    if (m_audio)
        m_audio->setInputDevice(s.inputDevice);

    // Injection mode / formatting and the global hotkey take effect immediately.
    applyInjectionSettings();
    setupHotkey();

    // Apply STT changes: language is cheap; a model change re-runs the
    // ensure/download/reload flow.
    if (m_stt) {
        if (s.sttLanguage != oldSttLanguage)
            m_stt->setLanguage(s.sttLanguage);
        if (s.sttModel != oldSttModel)
            ensureModelThenStart();   // m_settings already updated above
    }
    m_edgeDock->setLock(s.edgeLock, s.edgeHide);
}

void MainWindow::onExitClicked()
{
    if (m_settings.xMinimizesApp) {
        hide();
        if (m_tray) {
            m_tray->showMessage(tr("TrackType"),
                tr("Running in the system tray. Right-click the tray icon to quit."),
                QSystemTrayIcon::Information, 2000);
        }
    } else {
        qApp->quit();
    }
}

void MainWindow::onTrayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
        setVisible(!isVisible());
        if (isVisible()) { raise(); activateWindow(); }
    }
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
    m_edgeDock->setLock(m_settings.edgeLock, m_settings.edgeHide);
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
    if (m_titleLabel)
        m_titleLabel->setText(tr("TrackType"));
    if (m_settingsBtn) m_settingsBtn->setToolTip(tr("Settings"));
    if (m_exitBtn)     m_exitBtn->setToolTip(exitButtonToolTip());
    if (m_tray)        m_tray->setToolTip(tr("TrackType"));
    if (m_showAct)     m_showAct->setText(tr("Show / Hide"));
    updateDictationUi();
    if (m_undoAct)     m_undoAct->setText(tr("Undo Last Injection"));
    if (m_settingsAct) m_settingsAct->setText(tr("Settings…"));
    if (m_quitAct)     m_quitAct->setText(tr("Quit TrackType"));
}
