#include "setupdialog.h"

#include "appcontroller.h"
#include "levelmeter.h"
#include "statusdisplay.h"
#include "theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

SetupDialog::SetupDialog(AppController* app, const QUrl& typingPermissionPage, QWidget* parent)
    : QDialog(parent)
    , m_app(app)
    , m_permissionPage(typingPermissionPage)
    , m_intro(new QLabel)
    , m_lblMicrophone(new QLabel)
    , m_microphone(new QComboBox)
    , m_lblHotkey(new QLabel)
    , m_hotkey(new QKeySequenceEdit)
    , m_pushToTalk(new QCheckBox)
    , m_updates(new QCheckBox)
    , m_problem(new QLabel)
    , m_openPermission(new QPushButton)
    , m_lblTry(new QLabel)
    , m_try(new QPlainTextEdit)
    , m_dictate(new QPushButton)
    , m_done(new QPushButton)
{
    setStyleSheet(Theme::sheet("dialog-buttons") + Theme::sheet("settings"));
    setMinimumWidth(420);

    m_intro->setWordWrap(true);
    m_microphone->setObjectName("setupMicrophone");
    m_microphone->addItem(QString(), QString());
    for (const AudioInputDevice& dev : m_app->inputDevices())
        m_microphone->addItem(dev.name, dev.id);
    m_hotkey->setObjectName("setupHotkey");
    m_pushToTalk->setObjectName("setupPushToTalk");
    m_updates->setObjectName("setupUpdates");
    m_problem->setObjectName("typingProblem");
    m_problem->setWordWrap(true);
    m_openPermission->setProperty("flat", true);
    m_try->setObjectName("setupTry");
    m_try->setFixedHeight(80);
    m_dictate->setObjectName("setupDictate");
    m_dictate->setCheckable(true);
    m_dictate->setAutoDefault(false);
    // The words go to whatever has the focus, which must stay the field.
    m_dictate->setFocusPolicy(Qt::NoFocus);
    m_done->setObjectName("setupDone");
    m_done->setAutoDefault(false);   // Enter belongs to the field

    auto* form = new QFormLayout;
    form->addRow(m_lblMicrophone, m_microphone);
    form->addRow(m_lblHotkey, m_hotkey);
    form->addRow(m_pushToTalk);
    form->addRow(m_updates);

    auto* meter = new LevelMeter;
    meter->setStyleSheet(Theme::sheet("toolbar"));   // as in the toolbar
    connect(m_app, &AppController::inputLevelChanged, meter, &LevelMeter::setLevel);
    auto* dictateRow = new QHBoxLayout;
    dictateRow->addWidget(m_dictate);
    dictateRow->addWidget(meter);
    dictateRow->addStretch(1);
    dictateRow->addWidget(m_done);

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->addWidget(m_intro);
    root->addLayout(form);
    root->addWidget(m_problem);
    root->addWidget(m_openPermission, 0, Qt::AlignLeft);
    root->addWidget(m_lblTry);
    root->addWidget(m_try);
    root->addLayout(dictateRow);

    retranslateUi();
    showSettings();

    connect(m_microphone, &QComboBox::currentIndexChanged, this, [this]{
        apply([this](AppSettings& s){ s.inputDevice = m_microphone->currentData().toString(); });
    });
    connect(m_hotkey, &QKeySequenceEdit::editingFinished, this, [this]{
        apply([this](AppSettings& s){
            s.hotkey = m_hotkey->keySequence().toString(QKeySequence::PortableText);
        });
        m_try->setFocus();   // out of the key editor, which would take the hotkey
    });
    connect(m_pushToTalk, &QCheckBox::toggled, this, [this](bool on){
        apply([on](AppSettings& s){ s.hotkeyPushToTalk = on; });
    });
    connect(m_updates, &QCheckBox::toggled, this, [this](bool on){
        apply([on](AppSettings& s){ s.checkForUpdates = on; });
    });
    connect(m_openPermission, &QPushButton::clicked, this, [this]{
        QDesktopServices::openUrl(m_permissionPage);
    });
    connect(m_dictate, &QPushButton::clicked, this, [this](bool on){
        m_try->setFocus();
        m_app->setDictating(on);
    });
    connect(m_done, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_app, &AppController::stateChanged, this, &SetupDialog::showState);
    connect(m_app, &AppController::settingsApplied, this, &SetupDialog::showSettings);
    m_try->setFocus();
}

template <typename Change>
void SetupDialog::apply(Change&& change)
{
    AppSettings s = m_app->settings();
    change(s);
    m_app->applySettings(s);
}

void SetupDialog::done(int result)
{
    m_app->setDictating(false);
    QDialog::done(result);
    m_app->finishSetup();
}

// The settings in use, also when the Settings dialog changed them meanwhile.
void SetupDialog::showSettings()
{
    const AppSettings& s = m_app->settings();
    const QSignalBlocker b1(m_microphone), b2(m_hotkey), b3(m_pushToTalk), b4(m_updates);
    m_microphone->setCurrentIndex(qMax(0, m_microphone->findData(s.inputDevice)));
    m_hotkey->setKeySequence(QKeySequence(s.hotkey));
    m_pushToTalk->setChecked(s.hotkeyPushToTalk);
    m_updates->setChecked(s.checkForUpdates);
}

void SetupDialog::showState()
{
    const bool ready = m_app->isReady();
    m_dictate->setEnabled(ready);
    m_dictate->setChecked(m_app->isDictating());
    m_dictate->setText(m_app->isDictating() ? tr("Stop") : tr("Dictate"));
    // Until the model is there: what it is waiting for.
    m_lblTry->setText(ready ? tr("Try it: click Dictate and speak.")
                            : StatusDisplay::of(m_app->status()).text);
    showTypingProblem();
}

void SetupDialog::showTypingProblem()
{
    const QString problem = m_app->typingProblem();
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    m_openPermission->setVisible(!problem.isEmpty() && !m_permissionPage.isEmpty());
}

void SetupDialog::changeEvent(QEvent* e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslateUi();
    // Back from the system's settings, perhaps with the permission granted.
    if (e->type() == QEvent::ActivationChange && isActiveWindow())
        showTypingProblem();
}

void SetupDialog::retranslateUi()
{
    setWindowTitle(tr("Welcome to TrackType"));
    m_intro->setText(tr("TrackType types what you say into the window you are working in. "
                        "You can change all of this later in Settings."));
    m_lblMicrophone->setText(tr("Microphone:"));
    m_microphone->setItemText(0, tr("System default"));
    m_lblHotkey->setText(tr("Dictation hotkey:"));
    m_pushToTalk->setText(tr("Hold to talk (push-to-talk)"));
    m_updates->setText(tr("Check for updates"));
    m_openPermission->setText(tr("Open Accessibility Settings…"));
    m_try->setPlaceholderText(tr("Your words appear here."));
    m_done->setText(tr("Done"));
    showState();
}
