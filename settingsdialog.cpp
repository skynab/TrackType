#include "settingsdialog.h"
#include "audiocapture.h"
#include "commandseditor.h"
#include "languages.h"
#include "modelmanager.h"
#include "theme.h"
#include "uitranslator.h"
#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QAbstractButton>
#include <QPushButton>
#include <QSvgRenderer>
#include <QTabWidget>
#ifdef Q_OS_MACOS
#  include <QDesktopServices>
#  include <QUrl>
#endif

// Colours are Theme tokens (theme.h), filled in by Theme::css().  The orange
// QPushButton rules come from Theme::primaryButtonCss().
static const char* STYLE = R"(
QDialog {
    background: @background;
    color: @text-muted;
    font-family: "Segoe UI", Arial, sans-serif;
    font-size: 12px;
}
QGroupBox {
    color: @accent;
    border: 1px solid @text-muted;
    border-radius: 4px;
    margin-top: 10px;
    padding-top: 6px;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 8px;
    padding: 0 4px;
}
QTabWidget::pane {
    border: 1px solid @text-muted;
    border-radius: 4px;
    top: -1px;
}
QTabBar::tab {
    background: @surface;
    color: @text-muted;
    border: 1px solid @border;
    border-bottom: none;
    border-top-left-radius: 4px;
    border-top-right-radius: 4px;
    padding: 6px 14px;
    margin-right: 2px;
}
QTabBar::tab:selected { background: @background; color: @accent; }
QTabBar::tab:hover    { color: @accent-hover; }
QLabel  { color: @text-muted; }
QCheckBox { color: @text-muted; spacing: 6px; }
QCheckBox::indicator {
    width: 25px; height: 11px;
    border: none;
    border-radius: 0;
    background: transparent;
    image: url(:/icons/toggle_off.svg);
}
QCheckBox::indicator:checked {
    image: url(:/icons/toggle_on.svg);
}
QSpinBox, QDoubleSpinBox, QComboBox {
    background: @surface;
    color: @text-muted;
    border: 1px solid @border;
    border-radius: 3px;
    padding: 2px 4px;
}
QComboBox::drop-down { border: none; width: 18px; }
QComboBox QAbstractItemView {
    background: @background;
    color: @text-muted;
    border: 1px solid @border;
    selection-background-color: @accent;
    selection-color: @surface;
}
QSlider::groove:horizontal {
    height: 4px;
    background: @border;
    border-radius: 2px;
}
QSlider::handle:horizontal {
    width: 14px; height: 14px;
    background: @accent;
    border-radius: 7px;
    margin: -5px 0;
}
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QPushButton[flat=true] {
    background: @flat-button;
    color: @text;
}
QPushButton[flat=true]:hover { background: @flat-button-hover; }
)";

// ─────────────────────────────────────────────────────────────────────────────

SettingsDialog::SettingsDialog(const AppSettings& current,
                               QTranslator* appTranslator,
                               QWidget* parent)
    : QDialog(parent), m_settings(current), m_appTranslator(appTranslator)
{
    setWindowTitle(tr("TrackType — Settings"));
    setModal(true);
    setStyleSheet(Theme::primaryButtonCss() + Theme::css(STYLE));
    buildUi();
    loadFrom(current);

    // Seize sole control of the qApp translator for the dialog's lifetime.
    // Removing MainWindow's translator here ensures that when the user picks
    // English the preview system can install nothing and tr() correctly falls
    // through to source strings — even if the app was previously in another
    // language.  Screen repaints are deferred until the event loop runs, so
    // the two rapid LanguageChange events below produce no visible flicker.
    if (m_appTranslator)
        qApp->removeTranslator(m_appTranslator);

    // Warm up the preview for the starting language so the dialog reflects
    // the current language immediately.  Connected AFTER this call so the
    // combo's initial value doesn't fire a duplicate preview.
    applyLanguagePreview(current.language);

    connect(m_cmbLanguage, &QComboBox::currentIndexChanged, this, [this](){
        applyLanguagePreview(m_cmbLanguage->currentData().toString());
    });

    connect(m_buttons, &QDialogButtonBox::accepted, this, [this](){
        m_settings = readUi();
        accept();
    });
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_resetBtn, &QPushButton::clicked, this, [this](){
        loadFrom(AppSettings{});
    });
}

// ── Language preview ──────────────────────────────────────────────────────────

void SettingsDialog::applyLanguagePreview(const QString& lang)
{
    // Swap only the preview translator — do NOT restore m_appTranslator here.
    // m_appTranslator stays out of qApp for the entire dialog lifetime so that
    // choosing English (no preview translator) correctly shows English rather
    // than falling back to the previously-active language.
    if (m_previewTranslator) {
        qApp->removeTranslator(m_previewTranslator);
        delete m_previewTranslator;
        m_previewTranslator = nullptr;
    }

    if (lang != Languages::kSourceUiLanguage) {
        m_previewTranslator = loadUiTranslator(lang, this);
        if (m_previewTranslator)
            qApp->installTranslator(m_previewTranslator);
    }
    // Qt automatically broadcasts QEvent::LanguageChange to this dialog when
    // the translator list changes, which triggers changeEvent → retranslateUi().
}

void SettingsDialog::cleanupPreviewTranslator()
{
    if (m_previewTranslator) {
        qApp->removeTranslator(m_previewTranslator);
        delete m_previewTranslator;
        m_previewTranslator = nullptr;
    }
    // Hand the app translator back to qApp so that after the dialog closes
    // the main window reverts to its previous language (on Cancel) or
    // MainWindow::installLanguage can remove and replace it (on Accept).
    if (m_appTranslator) {
        qApp->installTranslator(m_appTranslator);
        m_appTranslator = nullptr; // ownership stays with MainWindow
    }
}

void SettingsDialog::done(int result)
{
    // Always clean up before closing so that MainWindow::installLanguage()
    // (called on Accept) starts with only its own translator installed, and
    // on Cancel the app reverts to whatever translator was active before the
    // dialog opened.
    cleanupPreviewTranslator();
    QDialog::done(result);
}

// ── Retranslation ─────────────────────────────────────────────────────────────

void SettingsDialog::changeEvent(QEvent* e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslateUi();
}

void SettingsDialog::retranslateUi()
{
    setWindowTitle(tr("TrackType — Settings"));

#ifdef Q_OS_MACOS
    m_lblPermissions->setText(tr("Permissions:"));
    m_btnAccessibility->setText(tr("Open Accessibility Settings…"));
#endif

    if (m_tabs) {
        m_tabs->setTabText(0, tr("Window"));
        m_tabs->setTabText(1, tr("Dictation"));
        m_tabs->setTabText(2, tr("Voice commands"));
    }
    m_commands->retranslateUi();
    m_lblEdgeLock->setText(tr("Lock to screen edge:"));
    m_cmbEdgeLock->setItemText(0, tr("None"));
    m_cmbEdgeLock->setItemText(1, tr("Left edge"));
    m_cmbEdgeLock->setItemText(2, tr("Right edge"));
    m_chkEdgeHide->setText(tr("Slide off screen when idle"));
    m_chkAlwaysOnTop->setText(tr("Always on top"));
    m_chkStartMinimized->setText(tr("Start minimized to tray"));
    m_chkXMinimizesApp->setText(tr("Top X minimizes app"));
    m_chkLaunchOnStartup->setText(tr("Launch on system startup"));
    m_chkAudio->setText(tr("Audio feedback"));
    m_lblInputDevice->setText(tr("Microphone:"));
    m_cmbInputDevice->setItemText(0, tr("System default"));
    m_lblSttModel->setText(tr("Speech model:"));
    m_lblSttLanguage->setText(tr("Speech language:"));
    m_cmbSttLanguage->setItemText(0, tr("Auto-detect"));
    for (int i = 0; i < m_cmbSttModel->count(); ++i)
        m_cmbSttModel->setItemText(i, ModelManager::displayLabel(
            ModelManager::modelInfo(m_cmbSttModel->itemData(i).toString())));
    m_lblInjectMode->setText(tr("Type text by:"));
    m_cmbInjectMode->setItemText(0, tr("Simulated keystrokes"));
    m_cmbInjectMode->setItemText(1, tr("Clipboard paste"));
    m_chkInjectPartials->setText(tr("Type partial results live"));
    m_chkAutoFormat->setText(tr("Auto spacing && capitalization"));
    m_lblHotkey->setText(tr("Dictation hotkey:"));
    m_chkPushToTalk->setText(tr("Hold to talk (push-to-talk)"));
    m_lblOpacity->setText(tr("Opacity:"));
    m_lblLanguage->setText(tr("Language:"));
    m_resetBtn->setText(tr("Reset to Defaults"));
}

// ── UI construction ───────────────────────────────────────────────────────────

namespace {
// The OptiTrack logo, app name and version across the top of the dialog.
QWidget* makeBrandHeader()
{
    auto* header = new QWidget;
    header->setObjectName("appHeader");
    header->setStyleSheet(
        Theme::css("QWidget#appHeader { background: @surface; border-radius: 6px; }"));

    auto* hLay = new QHBoxLayout(header);
    hLay->setContentsMargins(14, 10, 14, 10);
    hLay->setSpacing(14);

    // OptiTrack logo rendered from embedded SVG
    QSvgRenderer svgRend(QString(":/icons/optitrack_logo.svg"));
    const int logoH = 30;
    const int logoW = qRound(svgRend.defaultSize().width()
                             * logoH / double(svgRend.defaultSize().height()));
    QPixmap logoPx(logoW, logoH);
    logoPx.fill(Qt::transparent);
    QPainter logoPainter(&logoPx);
    svgRend.render(&logoPainter);

    auto* logoLbl = new QLabel;
    logoLbl->setPixmap(logoPx);
    logoLbl->setStyleSheet("background: transparent;");
    hLay->addWidget(logoLbl);

    // Vertical divider
    auto* vSep = new QFrame;
    vSep->setFrameShape(QFrame::VLine);
    vSep->setStyleSheet(Theme::css("color: @divider;"));
    hLay->addWidget(vSep);

    // App name + version
    auto* nameLay = new QVBoxLayout;
    nameLay->setSpacing(1);
    auto* appNameLbl = new QLabel("TrackType");
    appNameLbl->setStyleSheet(Theme::css(
        "color: @text; font-size: 16px; font-weight: bold; background: transparent;"));
#ifdef BUILD_NUMBER
#  define TC_STR_(x) #x
#  define TC_STR(x) TC_STR_(x)
    const QString build = QString::fromLatin1(" (build " TC_STR(BUILD_NUMBER) ")");
#else
    const QString build;
#endif
    auto* versionLbl = new QLabel(QStringLiteral("Version %1%2")
                                      .arg(QCoreApplication::applicationVersion(), build));
    versionLbl->setStyleSheet(Theme::css(
        "color: @text-faint; font-size: 11px; background: transparent;"));
    nameLay->addWidget(appNameLbl);
    nameLay->addWidget(versionLbl);
    hLay->addLayout(nameLay);
    hLay->addStretch(1);
    return header;
}

// A form layout for one settings page, laid out the same on every page.
QFormLayout* makePageForm(QWidget* page)
{
    auto* form = new QFormLayout(page);
    form->setSpacing(6);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->setLabelAlignment(Qt::AlignHCenter);
    return form;
}
} // namespace

void SettingsDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(14, 14, 14, 14);
    root->addWidget(makeBrandHeader());

    // Language is a global control: it sits above the tabs, not inside a page.
    // Language names are shown in their native script — intentionally not tr()
    m_lblLanguage = new QLabel(tr("Language:"));
    m_cmbLanguage = new QComboBox;
    m_cmbLanguage->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_cmbLanguage->setMinimumWidth(130);
    for (const Language& l : Languages::ui())
        m_cmbLanguage->addItem(l.nativeName, l.code);
    auto* langRow = new QHBoxLayout;
    langRow->addWidget(m_lblLanguage);
    langRow->addWidget(m_cmbLanguage);
    langRow->addStretch(1);
    root->addLayout(langRow);

    m_commands = new CommandsEditor;
    m_tabs = new QTabWidget;
    m_tabs->addTab(buildWindowPage(),    tr("Window"));
    m_tabs->addTab(buildDictationPage(), tr("Dictation"));
    m_tabs->addTab(m_commands,           tr("Voice commands"));
    root->addWidget(m_tabs);

    // ── Buttons ───────────────────────────────────────────────
    m_buttons  = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
#ifdef Q_OS_LINUX
    // On Linux/GTK the system theme injects icons into standard buttons; remove them.
    for (QAbstractButton* btn : m_buttons->buttons())
        btn->setIcon(QIcon());
#endif
    m_resetBtn = m_buttons->addButton(tr("Reset to Defaults"), QDialogButtonBox::ResetRole);
    root->addWidget(m_buttons);
}

QWidget* SettingsDialog::buildWindowPage()
{
    auto* page = new QWidget;
    auto* form = makePageForm(page);

    auto* opRow = new QHBoxLayout;
    m_opacitySlider = new QSlider(Qt::Horizontal);
    m_opacitySlider->setRange(20, 100);
    m_opacityLabel  = new QLabel("100%");
    m_opacityLabel->setFixedWidth(36);
    opRow->addWidget(m_opacitySlider);
    opRow->addWidget(m_opacityLabel);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int v){
        m_opacityLabel->setText(QString::number(v) + "%");
    });

    m_lblEdgeLock = new QLabel(tr("Lock to screen edge:"));
    m_cmbEdgeLock = new QComboBox;
    m_cmbEdgeLock->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_cmbEdgeLock->setMinimumWidth(110);
    m_cmbEdgeLock->addItem(tr("None"),       static_cast<int>(EdgeLock::None));
    m_cmbEdgeLock->addItem(tr("Left edge"),  static_cast<int>(EdgeLock::Left));
    m_cmbEdgeLock->addItem(tr("Right edge"), static_cast<int>(EdgeLock::Right));
    m_chkEdgeHide = new QCheckBox(tr("Slide off screen when idle"));
    connect(m_cmbEdgeLock, &QComboBox::currentIndexChanged,
            this, [this](int idx){ m_chkEdgeHide->setEnabled(idx != 0); });

    m_chkAlwaysOnTop    = new QCheckBox(tr("Always on top"));
    m_chkStartMinimized = new QCheckBox(tr("Start minimized to tray"));
    m_chkXMinimizesApp  = new QCheckBox(tr("Top X minimizes app"));
    m_chkLaunchOnStartup= new QCheckBox(tr("Launch on system startup"));
    m_chkAudio          = new QCheckBox(tr("Audio feedback"));

    m_lblOpacity  = new QLabel(tr("Opacity:"));
    form->addRow(m_lblOpacity, opRow);
    form->addRow(m_lblEdgeLock, m_cmbEdgeLock);
    form->addRow(m_chkEdgeHide);
    form->addRow(m_chkAlwaysOnTop);
    // "Start minimized to tray" hidden from the UI — not added to the layout.
    // The checkbox is still constructed above so load/save/retranslate refs stay valid.
    // form->addRow(m_chkStartMinimized);
    form->addRow(m_chkXMinimizesApp);
    form->addRow(m_chkLaunchOnStartup);
    form->addRow(m_chkAudio);

    return page;
}

QWidget* SettingsDialog::buildDictationPage()
{
    auto* page = new QWidget;
    auto* form = makePageForm(page);

    // Microphone selection — enumerated from AudioCapture; the first entry is the
    // system default (empty id) so the app follows OS default-device changes.
    m_lblInputDevice = new QLabel(tr("Microphone:"));
    m_cmbInputDevice = new QComboBox;
    m_cmbInputDevice->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_cmbInputDevice->setMinimumWidth(130);
    m_cmbInputDevice->addItem(tr("System default"), QString());
    for (const AudioInputDevice& dev : AudioCapture::availableDevices()) {
        const QString label = dev.isDefault
            ? tr("%1 (default)").arg(dev.name) : dev.name;
        m_cmbInputDevice->addItem(label, dev.id);
    }

    // Speech-to-text model selector (from the download catalog).
    m_lblSttModel = new QLabel(tr("Speech model:"));
    m_cmbSttModel = new QComboBox;
    m_cmbSttModel->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_cmbSttModel->setMinimumWidth(130);
    for (const ModelInfo& mi : ModelManager::catalog())
        m_cmbSttModel->addItem(ModelManager::displayLabel(mi), mi.name);

    // Speech recognition language.  Only meaningful for multilingual models, so
    // it is disabled (forced to English) when an English-only model is selected.
    m_lblSttLanguage = new QLabel(tr("Speech language:"));
    m_cmbSttLanguage = new QComboBox;
    m_cmbSttLanguage->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_cmbSttLanguage->setMinimumWidth(130);
    m_cmbSttLanguage->addItem(tr("Auto-detect"), "auto");
    for (const Language& l : Languages::speech())
        m_cmbSttLanguage->addItem(l.nativeName, l.code);

    // Disable the language picker for English-only (.en) models.
    connect(m_cmbSttModel, &QComboBox::currentIndexChanged,
            this, [this](int){
        const ModelInfo mi = ModelManager::modelInfo(
            m_cmbSttModel->currentData().toString());
        m_cmbSttLanguage->setEnabled(mi.multilingual);
        if (!mi.multilingual) {
            const int en = m_cmbSttLanguage->findData("en");
            if (en >= 0) m_cmbSttLanguage->setCurrentIndex(en);
        }
    });

    // Text-injection mode + behaviour.
    m_lblInjectMode = new QLabel(tr("Type text by:"));
    m_cmbInjectMode = new QComboBox;
    m_cmbInjectMode->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_cmbInjectMode->setMinimumWidth(130);
    m_cmbInjectMode->addItem(tr("Simulated keystrokes"),
                             int(InjectionMode::Type));
    m_cmbInjectMode->addItem(tr("Clipboard paste"),
                             int(InjectionMode::ClipboardPaste));
    m_chkInjectPartials = new QCheckBox(tr("Type partial results live"));
    m_chkAutoFormat     = new QCheckBox(tr("Auto spacing && capitalization"));

    // Live partials only make sense with simulated keystrokes (paste cannot
    // retract); disable the option in clipboard-paste mode.
    connect(m_cmbInjectMode, &QComboBox::currentIndexChanged,
            this, [this](int){
        const bool typeMode = m_cmbInjectMode->currentData().toInt()
                              == int(InjectionMode::Type);
        m_chkInjectPartials->setEnabled(typeMode);
    });

    // Global dictation hotkey.
    m_lblHotkey = new QLabel(tr("Dictation hotkey:"));
    m_hotkeyEdit = new QKeySequenceEdit;   // only the first chord is used
    m_chkPushToTalk = new QCheckBox(tr("Hold to talk (push-to-talk)"));

    form->addRow(m_lblInputDevice, m_cmbInputDevice);
    form->addRow(m_lblSttModel,    m_cmbSttModel);
    form->addRow(m_lblSttLanguage, m_cmbSttLanguage);
    form->addRow(m_lblInjectMode,  m_cmbInjectMode);
    form->addRow(m_chkInjectPartials);
    form->addRow(m_chkAutoFormat);
    form->addRow(m_lblHotkey,    m_hotkeyEdit);
    form->addRow(m_chkPushToTalk);

#ifdef Q_OS_MACOS
    // macOS needs Accessibility permission for TrackType to type into other apps.
    m_lblPermissions   = new QLabel(tr("Permissions:"));
    m_btnAccessibility = new QPushButton(tr("Open Accessibility Settings…"));
    m_btnAccessibility->setProperty("flat", true);
    connect(m_btnAccessibility, &QPushButton::clicked, this, [](){
        QDesktopServices::openUrl(QUrl(
            "x-apple.systempreferences:"
            "com.apple.preference.security?Privacy_Accessibility"));
    });
    form->addRow(m_lblPermissions, m_btnAccessibility);
#endif

    return page;
}

void SettingsDialog::loadFrom(const AppSettings& s)
{
    m_cmbEdgeLock->setCurrentIndex(static_cast<int>(s.edgeLock));
    m_chkEdgeHide->setChecked(s.edgeHide);
    m_chkEdgeHide->setEnabled(s.edgeLock != EdgeLock::None);

    m_opacitySlider->setValue(static_cast<int>(s.windowOpacity * 100));
    m_chkAlwaysOnTop->setChecked(s.alwaysOnTop);
    m_chkStartMinimized->setChecked(s.startMinimized);
    m_chkXMinimizesApp->setChecked(s.xMinimizesApp);
    m_chkLaunchOnStartup->setChecked(s.launchOnStartup);
    m_chkAudio->setChecked(s.audioFeedback);

    // Fall back to "System default" (index 0) when the saved device is gone.
    const int devIdx = m_cmbInputDevice->findData(s.inputDevice);
    m_cmbInputDevice->setCurrentIndex(devIdx >= 0 ? devIdx : 0);

    const int modIdx = m_cmbSttModel->findData(s.sttModel);
    m_cmbSttModel->setCurrentIndex(modIdx >= 0 ? modIdx : 0);

    const ModelInfo mi = ModelManager::modelInfo(s.sttModel);
    m_cmbSttLanguage->setEnabled(mi.multilingual);
    const int langIdx = m_cmbSttLanguage->findData(
        mi.multilingual ? s.sttLanguage : QStringLiteral("en"));
    m_cmbSttLanguage->setCurrentIndex(langIdx >= 0 ? langIdx : 0);

    const int modeIdx = m_cmbInjectMode->findData(int(s.injectionMode));
    m_cmbInjectMode->setCurrentIndex(modeIdx >= 0 ? modeIdx : 0);
    m_chkInjectPartials->setChecked(s.injectPartials);
    m_chkInjectPartials->setEnabled(s.injectionMode == InjectionMode::Type);
    m_chkAutoFormat->setChecked(s.autoFormat);

    m_hotkeyEdit->setKeySequence(QKeySequence(s.hotkey));
    m_chkPushToTalk->setChecked(s.hotkeyPushToTalk);

    m_commands->setCommands(s.commands);

    for (int i = 0; i < m_cmbLanguage->count(); ++i) {
        if (m_cmbLanguage->itemData(i).toString() == s.language) {
            m_cmbLanguage->setCurrentIndex(i);
            break;
        }
    }
}

AppSettings SettingsDialog::readUi() const
{
    AppSettings s;
    s.edgeLock = static_cast<EdgeLock>(m_cmbEdgeLock->currentIndex());
    s.edgeHide = m_chkEdgeHide->isChecked() && (s.edgeLock != EdgeLock::None);

    s.windowOpacity    = m_opacitySlider->value() / 100.0;
    s.alwaysOnTop      = m_chkAlwaysOnTop->isChecked();
    s.startMinimized   = m_chkStartMinimized->isChecked();
    s.xMinimizesApp    = m_chkXMinimizesApp->isChecked();
    s.launchOnStartup  = m_chkLaunchOnStartup->isChecked();
    s.audioFeedback    = m_chkAudio->isChecked();
    s.inputDevice      = m_cmbInputDevice->currentData().toString();
    s.sttModel         = m_cmbSttModel->currentData().toString();
    // English-only models pin the language to "en" (the picker is disabled).
    s.sttLanguage      = m_cmbSttLanguage->isEnabled()
        ? m_cmbSttLanguage->currentData().toString()
        : QStringLiteral("en");
    s.injectionMode    = InjectionMode(m_cmbInjectMode->currentData().toInt());
    s.injectPartials   = m_chkInjectPartials->isChecked()
                         && (s.injectionMode == InjectionMode::Type);
    s.autoFormat       = m_chkAutoFormat->isChecked();
    s.hotkey           = m_hotkeyEdit->keySequence().toString(QKeySequence::PortableText);
    s.hotkeyPushToTalk = m_chkPushToTalk->isChecked();

    s.commands         = m_commands->commands();

    s.language         = m_cmbLanguage->currentData().toString();
    return s;
}
