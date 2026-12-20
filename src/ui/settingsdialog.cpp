#include "settingsdialog.h"
#include "audiocapture.h"
#include "commandseditor.h"
#include "languages.h"
#include "modelmanager.h"
#include "theme.h"
#include "uilanguage.h"
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QSvgRenderer>
#include <QTabWidget>
#include <QVBoxLayout>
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

namespace {
// Extra roles on the microphone items, so their text can be rebuilt in another
// language: the device's own name, and whether it is the system default.
constexpr int kDeviceNameRole    = Qt::UserRole + 1;
constexpr int kDeviceDefaultRole = Qt::UserRole + 2;

// Set the text of `combo`'s item holding `data`.
void setItemText(QComboBox* combo, const QVariant& data, const QString& text)
{
    const int i = combo->findData(data);
    if (i >= 0)
        combo->setItemText(i, text);
}

// Select `combo`'s item holding `data`, or its first item if there is none.
void selectData(QComboBox* combo, const QVariant& data)
{
    const int i = combo->findData(data);
    combo->setCurrentIndex(i >= 0 ? i : 0);
}

// (Controls a rule enables or disables carry an object name, for the tests.)

// A combo box as every settings page lays them out.
QComboBox* makeCombo(int minimumWidth = 130)
{
    auto* combo = new QComboBox;
    combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    combo->setMinimumWidth(minimumWidth);
    return combo;
}
} // namespace

// ─────────────────────────────────────────────────────────────────────────────

SettingsDialog::SettingsDialog(const AppSettings& current,
                               UiLanguage* language,
                               QWidget* parent)
    : QDialog(parent), m_settings(current), m_language(language)
{
    setModal(true);
    setStyleSheet(Theme::primaryButtonCss() + Theme::css(STYLE));
    buildUi();
    retranslateUi();
    loadFrom(current);

    // Picking a language shows it at once, here and in the toolbar behind
    // (each retranslates on QEvent::LanguageChange).  Connected after
    // loadFrom(), so opening the dialog previews nothing.
    connect(m_cmbLanguage, &QComboBox::currentIndexChanged, this, [this](){
        m_language->preview(m_cmbLanguage->currentData().toString());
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

void SettingsDialog::done(int result)
{
    // Cancel goes back to the language in use.  On OK the preview stays up:
    // the caller makes it the language in use (UiLanguage::setLanguage).
    if (result != QDialog::Accepted)
        m_language->endPreview();
    QDialog::done(result);
}

// ── Text ──────────────────────────────────────────────────────────────────────

void SettingsDialog::changeEvent(QEvent* e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslateUi();
}

// Every text the dialog shows, in the current language.  The controls are
// built without text, so this is the only place it is written.
void SettingsDialog::retranslateUi()
{
    if (!m_tabs)
        return;   // not built yet

    setWindowTitle(tr("TrackType — Settings"));
    m_lblLanguage->setText(tr("Language:"));
    m_tabs->setTabText(0, tr("Window"));
    m_tabs->setTabText(1, tr("Dictation"));
    m_tabs->setTabText(2, tr("Voice commands"));
    m_commands->retranslateUi();

    // Window
    m_lblOpacity->setText(tr("Opacity:"));
    m_lblEdgeLock->setText(tr("Lock to screen edge:"));
    setItemText(m_cmbEdgeLock, int(EdgeLock::None),  tr("None"));
    setItemText(m_cmbEdgeLock, int(EdgeLock::Left),  tr("Left edge"));
    setItemText(m_cmbEdgeLock, int(EdgeLock::Right), tr("Right edge"));
    m_chkEdgeHide->setText(tr("Slide off screen when idle"));
    m_chkAlwaysOnTop->setText(tr("Always on top"));
    m_chkStartMinimized->setText(tr("Start minimized to tray"));
    m_chkXMinimizesApp->setText(tr("Top X minimizes app"));
    m_chkLaunchOnStartup->setText(tr("Launch on system startup"));
    m_chkAudio->setText(tr("Audio feedback"));

    // Dictation
    m_lblInputDevice->setText(tr("Microphone:"));
    for (int i = 0; i < m_cmbInputDevice->count(); ++i) {
        const QString name = m_cmbInputDevice->itemData(i, kDeviceNameRole).toString();
        if (name.isEmpty())
            m_cmbInputDevice->setItemText(i, tr("System default"));
        else if (m_cmbInputDevice->itemData(i, kDeviceDefaultRole).toBool())
            m_cmbInputDevice->setItemText(i, tr("%1 (default)").arg(name));
        else
            m_cmbInputDevice->setItemText(i, name);
    }
    m_lblSttModel->setText(tr("Speech model:"));
    for (int i = 0; i < m_cmbSttModel->count(); ++i)
        m_cmbSttModel->setItemText(i, ModelManager::displayLabel(
            ModelManager::modelInfo(m_cmbSttModel->itemData(i).toString())));
    m_lblSttLanguage->setText(tr("Speech language:"));
    setItemText(m_cmbSttLanguage, QStringLiteral("auto"), tr("Auto-detect"));
    m_lblInjectMode->setText(tr("Type text by:"));
    setItemText(m_cmbInjectMode, int(InjectionMode::Type),           tr("Simulated keystrokes"));
    setItemText(m_cmbInjectMode, int(InjectionMode::ClipboardPaste), tr("Clipboard paste"));
    m_chkInjectPartials->setText(tr("Type partial results live"));
    m_chkAutoFormat->setText(tr("Auto spacing && capitalization"));
    m_lblHotkey->setText(tr("Dictation hotkey:"));
    m_chkPushToTalk->setText(tr("Hold to talk (push-to-talk)"));
#ifdef Q_OS_MACOS
    m_lblPermissions->setText(tr("Permissions:"));
    m_btnAccessibility->setText(tr("Open Accessibility Settings…"));
#endif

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

    // OptiTrack logo rendered from embedded SVG (absent where the app's
    // resources are not linked in, e.g. the unit tests).
    QSvgRenderer svgRend(QString(":/icons/optitrack_logo.svg"));
    if (svgRend.isValid() && !svgRend.defaultSize().isEmpty()) {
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
    }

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
    m_lblLanguage = new QLabel;
    m_cmbLanguage = makeCombo();
    for (const Language& l : Languages::ui())
        m_cmbLanguage->addItem(l.nativeName, l.code);
    auto* langRow = new QHBoxLayout;
    langRow->addWidget(m_lblLanguage);
    langRow->addWidget(m_cmbLanguage);
    langRow->addStretch(1);
    root->addLayout(langRow);

    m_commands = new CommandsEditor;
    m_tabs = new QTabWidget;
    m_tabs->addTab(buildWindowPage(),    QString());
    m_tabs->addTab(buildDictationPage(), QString());
    m_tabs->addTab(m_commands,           QString());
    root->addWidget(m_tabs);

    // ── Buttons ───────────────────────────────────────────────
    m_buttons  = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
#ifdef Q_OS_LINUX
    // On Linux/GTK the system theme injects icons into standard buttons; remove them.
    for (QAbstractButton* btn : m_buttons->buttons())
        btn->setIcon(QIcon());
#endif
    m_resetBtn = m_buttons->addButton(QString(), QDialogButtonBox::ResetRole);
    root->addWidget(m_buttons);
}

QWidget* SettingsDialog::buildWindowPage()
{
    auto* page = new QWidget;
    auto* form = makePageForm(page);

    m_lblOpacity    = new QLabel;
    m_opacitySlider = new QSlider(Qt::Horizontal);
    m_opacitySlider->setRange(qRound(AppSettings::kMinOpacity * 100), 100);
    m_opacityLabel  = new QLabel("100%");
    m_opacityLabel->setFixedWidth(36);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int v){
        m_opacityLabel->setText(QString::number(v) + "%");
    });
    auto* opRow = new QHBoxLayout;
    opRow->addWidget(m_opacitySlider);
    opRow->addWidget(m_opacityLabel);

    m_lblEdgeLock = new QLabel;
    m_cmbEdgeLock = makeCombo(110);
    m_cmbEdgeLock->setObjectName("edgeLock");
    m_cmbEdgeLock->addItem(QString(), int(EdgeLock::None));
    m_cmbEdgeLock->addItem(QString(), int(EdgeLock::Left));
    m_cmbEdgeLock->addItem(QString(), int(EdgeLock::Right));
    m_chkEdgeHide = new QCheckBox;
    m_chkEdgeHide->setObjectName("edgeHide");
    connect(m_cmbEdgeLock, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateEnabled);

    m_chkAlwaysOnTop     = new QCheckBox;
    m_chkStartMinimized  = new QCheckBox;
    m_chkStartMinimized->setObjectName("startMinimized");
    m_chkXMinimizesApp   = new QCheckBox;
    m_chkLaunchOnStartup = new QCheckBox;
    m_chkAudio           = new QCheckBox;

    form->addRow(m_lblOpacity, opRow);
    form->addRow(m_lblEdgeLock, m_cmbEdgeLock);
    form->addRow(m_chkEdgeHide);
    form->addRow(m_chkAlwaysOnTop);
    form->addRow(m_chkStartMinimized);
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
    m_lblInputDevice = new QLabel;
    m_cmbInputDevice = makeCombo();
    m_cmbInputDevice->addItem(QString(), QString());
    for (const AudioInputDevice& dev : AudioCapture::availableDevices()) {
        m_cmbInputDevice->addItem(QString(), dev.id);
        const int i = m_cmbInputDevice->count() - 1;
        m_cmbInputDevice->setItemData(i, dev.name,      kDeviceNameRole);
        m_cmbInputDevice->setItemData(i, dev.isDefault, kDeviceDefaultRole);
    }

    // Speech-to-text model selector (from the download catalog).
    m_lblSttModel = new QLabel;
    m_cmbSttModel = makeCombo();
    m_cmbSttModel->setObjectName("sttModel");
    for (const ModelInfo& mi : ModelManager::catalog())
        m_cmbSttModel->addItem(QString(), mi.name);
    connect(m_cmbSttModel, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateEnabled);

    // Speech recognition language (multilingual models only).
    m_lblSttLanguage = new QLabel;
    m_cmbSttLanguage = makeCombo();
    m_cmbSttLanguage->setObjectName("sttLanguage");
    m_cmbSttLanguage->addItem(QString(), QStringLiteral("auto"));
    for (const Language& l : Languages::speech())
        m_cmbSttLanguage->addItem(l.nativeName, l.code);   // native script, not tr()

    // Text-injection mode + behaviour.
    m_lblInjectMode = new QLabel;
    m_cmbInjectMode = makeCombo();
    m_cmbInjectMode->setObjectName("injectMode");
    m_cmbInjectMode->addItem(QString(), int(InjectionMode::Type));
    m_cmbInjectMode->addItem(QString(), int(InjectionMode::ClipboardPaste));
    connect(m_cmbInjectMode, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateEnabled);
    m_chkInjectPartials = new QCheckBox;
    m_chkInjectPartials->setObjectName("injectPartials");
    m_chkAutoFormat     = new QCheckBox;

    // Global dictation hotkey.
    m_lblHotkey     = new QLabel;
    m_hotkeyEdit    = new QKeySequenceEdit;   // only the first chord is used
    m_chkPushToTalk = new QCheckBox;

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
    m_lblPermissions   = new QLabel;
    m_btnAccessibility = new QPushButton;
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

// ── Settings ↔ controls ───────────────────────────────────────────────────────

void SettingsDialog::updateEnabled()
{
    const bool multilingual =
        AppSettings::speechLanguageSelectable(m_cmbSttModel->currentData().toString());
    m_cmbSttLanguage->setEnabled(multilingual);
    if (!multilingual)
        selectData(m_cmbSttLanguage, QStringLiteral("en"));   // what it decodes

    m_chkInjectPartials->setEnabled(AppSettings::partialsAvailable(
        InjectionMode(m_cmbInjectMode->currentData().toInt())));
    m_chkEdgeHide->setEnabled(AppSettings::edgeHideAvailable(
        EdgeLock(m_cmbEdgeLock->currentData().toInt())));
}

void SettingsDialog::loadFrom(const AppSettings& s)
{
    m_opacitySlider->setValue(qRound(s.windowOpacity * 100));
    selectData(m_cmbEdgeLock, int(s.edgeLock));
    m_chkEdgeHide->setChecked(s.edgeHide);
    m_chkAlwaysOnTop->setChecked(s.alwaysOnTop);
    m_chkStartMinimized->setChecked(s.startMinimized);
    m_chkXMinimizesApp->setChecked(s.xMinimizesApp);
    m_chkLaunchOnStartup->setChecked(s.launchOnStartup);
    m_chkAudio->setChecked(s.audioFeedback);

    selectData(m_cmbInputDevice, s.inputDevice);   // a device that is gone: system default
    selectData(m_cmbSttModel, s.sttModel);
    selectData(m_cmbSttLanguage, s.sttLanguage);
    selectData(m_cmbInjectMode, int(s.injectionMode));
    m_chkInjectPartials->setChecked(s.injectPartials);
    m_chkAutoFormat->setChecked(s.autoFormat);
    m_hotkeyEdit->setKeySequence(QKeySequence(s.hotkey));
    m_chkPushToTalk->setChecked(s.hotkeyPushToTalk);

    m_commands->setCommands(s.commands);

    const int lang = m_cmbLanguage->findData(s.language);
    if (lang >= 0)
        m_cmbLanguage->setCurrentIndex(lang);

    updateEnabled();   // after the model: it may select the speech language
}

// What the dialog shows, on top of the settings it was opened with, through
// normalized(): that, not the enabled state of a control, decides what goes
// together.
AppSettings SettingsDialog::readUi() const
{
    AppSettings s = m_settings;

    s.windowOpacity    = m_opacitySlider->value() / 100.0;
    s.edgeLock         = EdgeLock(m_cmbEdgeLock->currentData().toInt());
    s.edgeHide         = m_chkEdgeHide->isChecked();
    s.alwaysOnTop      = m_chkAlwaysOnTop->isChecked();
    s.startMinimized   = m_chkStartMinimized->isChecked();
    s.xMinimizesApp    = m_chkXMinimizesApp->isChecked();
    s.launchOnStartup  = m_chkLaunchOnStartup->isChecked();
    s.audioFeedback    = m_chkAudio->isChecked();

    s.inputDevice      = m_cmbInputDevice->currentData().toString();
    s.sttModel         = m_cmbSttModel->currentData().toString();
    s.sttLanguage      = m_cmbSttLanguage->currentData().toString();
    s.injectionMode    = InjectionMode(m_cmbInjectMode->currentData().toInt());
    s.injectPartials   = m_chkInjectPartials->isChecked();
    s.autoFormat       = m_chkAutoFormat->isChecked();
    s.hotkey           = m_hotkeyEdit->keySequence().toString(QKeySequence::PortableText);
    s.hotkeyPushToTalk = m_chkPushToTalk->isChecked();

    s.commands         = m_commands->commands();

    s.language         = m_cmbLanguage->currentData().toString();
    return s.normalized();
}
