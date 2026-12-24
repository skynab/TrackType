#include "settingsdialog.h"
#include "commandseditor.h"
#include "languages.h"
#include "modelcatalog.h"
#include "theme.h"
#include "uilanguage.h"
#include "version.h"
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSlider>
#include <QSvgRenderer>
#include <QTabWidget>
#include <QVBoxLayout>

#include <type_traits>
#include <utility>

namespace {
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
                               const QList<AudioInputDevice>& inputDevices,
                               const ModelCatalog* models,
                               std::function<QString()> typingProblem,
                               const QUrl& typingPermissionPage,
                               UiLanguage* language,
                               QWidget* parent)
    : QDialog(parent), m_settings(current), m_models(models)
    , m_typingProblem(std::move(typingProblem)), m_typingPermissionPage(typingPermissionPage)
    , m_language(language)
{
    setModal(true);
    // The brand header's pieces are styled there too, by object name.
    setStyleSheet(Theme::sheet("dialog-buttons") + Theme::sheet("settings"));
    buildUi(inputDevices);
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
    // Back from the system's settings, perhaps with the permission granted.
    if (e->type() == QEvent::ActivationChange && isActiveWindow() && m_lblTypingProblem)
        updateTypingProblem();
}

// Every text the dialog shows, in the current language: each is written by the
// addText() call that stands where its control is built.
void SettingsDialog::retranslateUi()
{
    for (const auto& write : m_texts)
        write();
}

void SettingsDialog::addText(std::function<void()> write)
{
    m_texts.push_back(std::move(write));
}

QLabel* SettingsDialog::makeLabel(const char* text)
{
    auto* label = new QLabel;
    addText([label, text]{ label->setText(tr(text)); });
    return label;
}

void SettingsDialog::addChoice(QComboBox* combo, const QVariant& data, const char* text)
{
    const int i = combo->count();
    combo->addItem(QString(), data);
    addText([combo, i, text]{ combo->setItemText(i, tr(text)); });
}

void SettingsDialog::addTab(QWidget* page, const char* text)
{
    const int i = m_tabs->addTab(page, QString());
    addText([this, i, text]{ m_tabs->setTabText(i, tr(text)); });
}

// ── Preferences ↔ controls ────────────────────────────────────────────────────

void SettingsDialog::bind(std::function<void(const AppSettings&)> show,
                          std::function<void(AppSettings&)> read)
{
    m_bindings.push_back({std::move(show), std::move(read)});
}

// The items' data is the preference: a string, or an enum as its int.
template <typename T>
void SettingsDialog::bind(QComboBox* combo, T AppSettings::*preference)
{
    if constexpr (std::is_enum_v<T>) {
        bind([=](const AppSettings& s){ selectData(combo, int(s.*preference)); },
             [=](AppSettings& s){ s.*preference = T(combo->currentData().toInt()); });
    } else {
        bind([=](const AppSettings& s){ selectData(combo, s.*preference); },
             [=](AppSettings& s){ s.*preference = combo->currentData().template value<T>(); });
    }
}

QCheckBox* SettingsDialog::addCheck(QFormLayout* form, const char* text,
                                    bool AppSettings::*preference)
{
    auto* check = new QCheckBox;
    addText([check, text]{ check->setText(tr(text)); });
    bind([=](const AppSettings& s){ check->setChecked(s.*preference); },
         [=](AppSettings& s){ s.*preference = check->isChecked(); });
    form->addRow(check);
    return check;
}

// ── UI construction ───────────────────────────────────────────────────────────

namespace {
// The OptiTrack logo, app name and version across the top of the dialog.
QWidget* makeBrandHeader()
{
    auto* header = new QWidget;
    header->setObjectName("appHeader");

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
        logoLbl->setObjectName("brandLogo");
        hLay->addWidget(logoLbl);

        // Vertical divider
        auto* vSep = new QFrame;
        vSep->setFrameShape(QFrame::VLine);
        vSep->setObjectName("brandDivider");
        hLay->addWidget(vSep);
    }

    // App name + version
    auto* nameLay = new QVBoxLayout;
    nameLay->setSpacing(1);
    auto* appNameLbl = new QLabel("TrackType");
    appNameLbl->setObjectName("brandName");
    // A local build has no build number to show.
    const QString build = Version::kBuildNumber > 0
        ? QStringLiteral(" (build %1)").arg(Version::kBuildNumber) : QString();
    auto* versionLbl = new QLabel(QStringLiteral("Version %1%2")
                                      .arg(QCoreApplication::applicationVersion(), build));
    versionLbl->setObjectName("brandVersion");
    // Both are English in every language, so they stay left to right.
    appNameLbl->setLayoutDirection(Qt::LeftToRight);
    versionLbl->setLayoutDirection(Qt::LeftToRight);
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

void SettingsDialog::buildUi(const QList<AudioInputDevice>& inputDevices)
{
    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(14, 14, 14, 14);
    root->addWidget(makeBrandHeader());

    addText([this]{ setWindowTitle(tr("TrackType — Settings")); });

    // Language is a global control: it sits above the tabs, not inside a page.
    // Language names are shown in their native script — intentionally not tr()
    m_cmbLanguage = makeCombo();
    for (const Language& l : Languages::ui())
        m_cmbLanguage->addItem(l.nativeName, l.code);
    bind(m_cmbLanguage, &AppSettings::language);
    auto* langRow = new QHBoxLayout;
    langRow->addWidget(makeLabel(QT_TR_NOOP("Language:")));
    langRow->addWidget(m_cmbLanguage);
    langRow->addStretch(1);
    root->addLayout(langRow);

    m_tabs = new QTabWidget;
    addTab(buildWindowPage(),                QT_TR_NOOP("Window"));
    addTab(buildDictationPage(inputDevices), QT_TR_NOOP("Dictation"));
    addTab(buildCommandsPage(),              QT_TR_NOOP("Voice commands"));
    root->addWidget(m_tabs);

    // ── Buttons ───────────────────────────────────────────────
    m_buttons  = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    // Some desktop themes (GTK's) put icons on the standard buttons; remove them.
    for (QAbstractButton* btn : m_buttons->buttons())
        btn->setIcon(QIcon());
    // Qt's own translations are not installed, so their texts are ours.
    addText([this]{
        m_buttons->button(QDialogButtonBox::Ok)->setText(tr("OK"));
        m_buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    });
    m_resetBtn = m_buttons->addButton(QString(), QDialogButtonBox::ResetRole);
    addText([this]{ m_resetBtn->setText(tr("Reset to Defaults")); });
    root->addWidget(m_buttons);
}

QWidget* SettingsDialog::buildWindowPage()
{
    auto* page = new QWidget;
    auto* form = makePageForm(page);

    auto* opacity = new QSlider(Qt::Horizontal);
    opacity->setRange(qRound(AppSettings::kMinOpacity * 100), 100);
    // Left to right in every language: the style sheet fills the groove on the
    // left of the handle, which in a mirrored slider is the wrong side.
    opacity->setLayoutDirection(Qt::LeftToRight);
    auto* percent = new QLabel("100%");
    percent->setFixedWidth(36);
    connect(opacity, &QSlider::valueChanged, percent, [percent](int v){
        percent->setText(QString::number(v) + "%");
    });
    bind([opacity](const AppSettings& s){ opacity->setValue(qRound(s.windowOpacity * 100)); },
         [opacity](AppSettings& s){ s.windowOpacity = opacity->value() / 100.0; });
    auto* opRow = new QHBoxLayout;
    opRow->addWidget(opacity);
    opRow->addWidget(percent);
    form->addRow(makeLabel(QT_TR_NOOP("Opacity:")), opRow);

    m_cmbEdgeLock = makeCombo(110);
    m_cmbEdgeLock->setObjectName("edgeLock");
    addChoice(m_cmbEdgeLock, int(EdgeLock::None),  QT_TR_NOOP("None"));
    addChoice(m_cmbEdgeLock, int(EdgeLock::Left),  QT_TR_NOOP("Left edge"));
    addChoice(m_cmbEdgeLock, int(EdgeLock::Right), QT_TR_NOOP("Right edge"));
    bind(m_cmbEdgeLock, &AppSettings::edgeLock);
    connect(m_cmbEdgeLock, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateEnabled);
    form->addRow(makeLabel(QT_TR_NOOP("Lock to screen edge:")), m_cmbEdgeLock);
    m_chkEdgeHide = addCheck(form, QT_TR_NOOP("Slide off screen when idle"), &AppSettings::edgeHide);
    m_chkEdgeHide->setObjectName("edgeHide");

    addCheck(form, QT_TR_NOOP("Always on top"), &AppSettings::alwaysOnTop);
    addCheck(form, QT_TR_NOOP("Start minimized to tray"), &AppSettings::startMinimized)
        ->setObjectName("startMinimized");
    addCheck(form, QT_TR_NOOP("Top X minimizes app"), &AppSettings::xMinimizesApp);
    addCheck(form, QT_TR_NOOP("Launch on system startup"), &AppSettings::launchOnStartup);
    addCheck(form, QT_TR_NOOP("Audio feedback"), &AppSettings::audioFeedback);
    addCheck(form, QT_TR_NOOP("Check for updates"), &AppSettings::checkForUpdates);

    return page;
}

QWidget* SettingsDialog::buildCommandsPage()
{
    auto* page = new QWidget;
    auto* lay  = new QVBoxLayout(page);
    lay->setContentsMargins(0, 0, 0, 0);

    auto* commands = new CommandsEditor;
    addText([commands]{ commands->retranslateUi(); });
    bind([commands](const AppSettings& s){ commands->setCommands(s.commands); },
         [commands](AppSettings& s){ s.commands = commands->commands(); });
    lay->addWidget(commands);

    auto* form = new QFormLayout;
    form->setContentsMargins(12, 0, 12, 12);
    m_chkInlineCommands = addCheck(form, QT_TR_NOOP("Also recognize commands within a sentence"),
                                   &AppSettings::inlineCommands);
    m_chkInlineCommands->setObjectName("inlineCommands");
    lay->addLayout(form);
    return page;
}

QWidget* SettingsDialog::buildDictationPage(const QList<AudioInputDevice>& inputDevices)
{
    auto* page = new QWidget;
    auto* form = makePageForm(page);

    // Microphone selection — the inputs the caller listed, after the system
    // default (empty id), so the app can follow OS default-device changes.  A
    // chosen one that is gone shows as the system default.
    auto* microphone = makeCombo();
    microphone->setObjectName("inputDevice");
    addChoice(microphone, QString(), QT_TR_NOOP("System default"));
    for (const AudioInputDevice& dev : inputDevices) {
        const int i = microphone->count();
        microphone->addItem(dev.name, dev.id);
        if (dev.isDefault)
            addText([microphone, i, name = dev.name]{
                microphone->setItemText(i, tr("%1 (default)").arg(name));
            });
    }
    bind(microphone, &AppSettings::inputDevice);
    form->addRow(makeLabel(QT_TR_NOOP("Microphone:")), microphone);

    // Speech-to-text model selector: the download catalog and the user's own.
    // A chosen one that is gone stays listed, so that OK keeps the choice.
    m_cmbSttModel = makeCombo();
    m_cmbSttModel->setObjectName("sttModel");
    for (const ModelInfo& model : m_models->available()) {
        const int i = m_cmbSttModel->count();
        m_cmbSttModel->addItem(QString(), model.name);
        addText([this, i, model]{
            m_cmbSttModel->setItemText(i, ModelCatalog::displayLabel(model));
        });
    }
    if (!m_models->find(m_settings.sttModel)) {
        const int i = m_cmbSttModel->count();
        m_cmbSttModel->addItem(QString(), m_settings.sttModel);
        addText([this, i, name = m_settings.sttModel]{
            m_cmbSttModel->setItemText(i, tr("%1 (not found)").arg(name));
        });
    }
    bind(m_cmbSttModel, &AppSettings::sttModel);
    connect(m_cmbSttModel, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateEnabled);
    form->addRow(makeLabel(QT_TR_NOOP("Speech model:")), m_cmbSttModel);

    // Speech recognition language (multilingual models only).  After the model:
    // showing an English-only one selects English here (updateEnabled()).
    m_cmbSttLanguage = makeCombo();
    m_cmbSttLanguage->setObjectName("sttLanguage");
    addChoice(m_cmbSttLanguage, QStringLiteral("auto"), QT_TR_NOOP("Auto-detect"));
    for (const Language& l : Languages::speech())
        m_cmbSttLanguage->addItem(l.nativeName, l.code);   // native script, not tr()
    bind(m_cmbSttLanguage, &AppSettings::sttLanguage);
    form->addRow(makeLabel(QT_TR_NOOP("Speech language:")), m_cmbSttLanguage);

    // Names and terms to expect, with commas between them.
    auto* vocabulary = new QLineEdit;
    vocabulary->setObjectName("vocabulary");
    vocabulary->setMinimumWidth(220);
    addText([vocabulary]{
        vocabulary->setPlaceholderText(tr("Separate with commas"));
    });
    bind([vocabulary](const AppSettings& s){
             vocabulary->setText(s.vocabulary.join(QStringLiteral(", ")));
             vocabulary->setCursorPosition(0);
         },
         [vocabulary](AppSettings& s){
             static const QRegularExpression comma(QStringLiteral("[,\u060C\u3001\uFF0C]"));
             s.vocabulary = vocabulary->text().split(comma);   // normalized() tidies them
         });
    form->addRow(makeLabel(QT_TR_NOOP("Names and terms:")), vocabulary);

    // Text-injection mode + behaviour.
    m_cmbInjectMode = makeCombo();
    m_cmbInjectMode->setObjectName("injectMode");
    addChoice(m_cmbInjectMode, int(InjectionMode::Type), QT_TR_NOOP("Simulated keystrokes"));
    addChoice(m_cmbInjectMode, int(InjectionMode::ClipboardPaste), QT_TR_NOOP("Clipboard paste"));
    bind(m_cmbInjectMode, &AppSettings::injectionMode);
    connect(m_cmbInjectMode, &QComboBox::currentIndexChanged, this, &SettingsDialog::updateEnabled);
    form->addRow(makeLabel(QT_TR_NOOP("Type text by:")), m_cmbInjectMode);
    m_chkInjectPartials = addCheck(form, QT_TR_NOOP("Type partial results live"),
                                   &AppSettings::injectPartials);
    m_chkInjectPartials->setObjectName("injectPartials");
    m_chkAutoFormat = addCheck(form, QT_TR_NOOP("Auto spacing && capitalization"),
                               &AppSettings::autoFormat);
    m_chkAutoFormat->setObjectName("autoFormat");
    addCheck(form, QT_TR_NOOP("Keep a history of dictated text"), &AppSettings::keepHistory);
    connect(m_chkAutoFormat, &QCheckBox::toggled, this, &SettingsDialog::updateEnabled);

    // Global dictation hotkey.
    auto* hotkey = new QKeySequenceEdit;   // only the first chord is used
    bind([hotkey](const AppSettings& s){ hotkey->setKeySequence(QKeySequence(s.hotkey)); },
         [hotkey](AppSettings& s){
             s.hotkey = hotkey->keySequence().toString(QKeySequence::PortableText);
         });
    form->addRow(makeLabel(QT_TR_NOOP("Dictation hotkey:")), hotkey);
    addCheck(form, QT_TR_NOOP("Hold to talk (push-to-talk)"), &AppSettings::hotkeyPushToTalk);

    // Why nothing can be typed into other apps, when that is so.
    m_lblTypingProblem = new QLabel;
    m_lblTypingProblem->setObjectName("typingProblem");
    m_lblTypingProblem->setWordWrap(true);
    form->addRow(m_lblTypingProblem);

    // Where typing takes a permission (macOS: Accessibility), the way there,
    // shown with the problem.
    if (!m_typingPermissionPage.isEmpty()) {
        m_lblPermissions   = makeLabel(QT_TR_NOOP("Permissions:"));
        m_btnAccessibility = new QPushButton;
        m_btnAccessibility->setObjectName("openAccessibility");
        m_btnAccessibility->setProperty("flat", true);
        addText([this]{ m_btnAccessibility->setText(tr("Open Accessibility Settings…")); });
        connect(m_btnAccessibility, &QPushButton::clicked, this, [this](){
            QDesktopServices::openUrl(m_typingPermissionPage);
        });
        form->addRow(m_lblPermissions, m_btnAccessibility);
    }
    addText([this]{ updateTypingProblem(); });

    return page;
}

// ── Settings ↔ controls ───────────────────────────────────────────────────────

void SettingsDialog::updateEnabled()
{
    const bool multilingual =
        AppSettings::speechLanguageSelectable(*m_models, m_cmbSttModel->currentData().toString());
    m_cmbSttLanguage->setEnabled(multilingual);
    if (!multilingual)
        selectData(m_cmbSttLanguage, QStringLiteral("en"));   // what it decodes

    m_chkInjectPartials->setEnabled(AppSettings::partialsAvailable(
        InjectionMode(m_cmbInjectMode->currentData().toInt())));
    m_chkInlineCommands->setEnabled(
        AppSettings::inlineCommandsAvailable(m_chkAutoFormat->isChecked()));
    m_chkEdgeHide->setEnabled(AppSettings::edgeHideAvailable(
        EdgeLock(m_cmbEdgeLock->currentData().toInt())));
}

void SettingsDialog::updateTypingProblem()
{
    const QString problem = m_typingProblem ? m_typingProblem() : QString();
    m_lblTypingProblem->setText(problem);
    m_lblTypingProblem->setVisible(!problem.isEmpty());
    if (m_btnAccessibility) {
        m_lblPermissions->setVisible(!problem.isEmpty());
        m_btnAccessibility->setVisible(!problem.isEmpty());
    }
}

void SettingsDialog::loadFrom(const AppSettings& s)
{
    for (const Binding& b : m_bindings)
        b.show(s);
    updateEnabled();
}

// What the dialog shows, on top of the settings it was opened with, through
// normalized(): that, not the enabled state of a control, decides what goes
// together.
AppSettings SettingsDialog::readUi() const
{
    AppSettings s = m_settings;
    for (const Binding& b : m_bindings)
        b.read(s);
    return s.normalized(*m_models);
}
