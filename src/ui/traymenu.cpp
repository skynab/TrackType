#include "traymenu.h"

#include <QAction>
#include <QIcon>
#include <QMenu>

#include "theme.h"

TrayMenu::TrayMenu(QObject* parent)
    : QObject(parent)
{
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;

    m_tray = new QSystemTrayIcon(QIcon(":/icons/app.svg"), this);

    m_menu = std::make_unique<QMenu>();
    m_menu->setStyleSheet(Theme::sheet("tray-menu"));
    m_showAct = m_menu->addAction(QString());
    m_menu->addSeparator();
    m_dictateAct = m_menu->addAction(QString());
    m_pauseAct   = m_menu->addAction(QString());
    m_undoAct    = m_menu->addAction(QString());
    m_historyAct = m_menu->addAction(QString());
    m_menu->addSeparator();
    m_updateAct   = m_menu->addAction(QString());
    m_settingsAct = m_menu->addAction(QString());
    m_quitAct     = m_menu->addAction(QString());

    // Until the session reports: nothing to start, pause or undo yet.
    m_dictateAct->setEnabled(false);
    m_pauseAct->setEnabled(false);
    m_undoAct->setEnabled(false);
    m_historyAct->setVisible(false);
    m_updateAct->setVisible(false);

    connect(m_showAct,     &QAction::triggered, this, &TrayMenu::showHideRequested);
    connect(m_dictateAct,  &QAction::triggered, this, &TrayMenu::dictateRequested);
    connect(m_pauseAct,    &QAction::triggered, this, &TrayMenu::pauseRequested);
    connect(m_undoAct,     &QAction::triggered, this, &TrayMenu::undoRequested);
    connect(m_historyAct,  &QAction::triggered, this, &TrayMenu::historyRequested);
    connect(m_updateAct,   &QAction::triggered, this, &TrayMenu::updateRequested);
    connect(m_settingsAct, &QAction::triggered, this, &TrayMenu::settingsRequested);
    connect(m_quitAct,     &QAction::triggered, this, &TrayMenu::quitRequested);
    connect(m_tray, &QSystemTrayIcon::activated,
            this, [this](QSystemTrayIcon::ActivationReason reason){
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
            emit iconActivated();
    });

    updateTexts();
    m_tray->setContextMenu(m_menu.get());
    m_tray->show();
}

// The icon goes first: it refers to the menu.
TrayMenu::~TrayMenu()
{
    delete m_tray;
}

void TrayMenu::setDictationState(bool ready, bool dictating, bool paused, bool canUndo)
{
    if (!m_tray)
        return;
    m_dictating = dictating;
    m_paused    = paused;
    m_dictateAct->setEnabled(ready);
    m_pauseAct->setEnabled(dictating);   // only meaningful while dictating
    m_undoAct->setEnabled(canUndo);
    updateTexts();
}

void TrayMenu::setStatus(const QString& text)
{
    m_status = text;
    if (m_tray)
        m_tray->setToolTip(tr("TrackType — %1").arg(text));
}

void TrayMenu::showMessage(const QString& title, const QString& text,
                           QSystemTrayIcon::MessageIcon icon, int msecs)
{
    if (m_tray)
        m_tray->showMessage(title, text, icon, msecs);
}

void TrayMenu::setHistoryAvailable(bool available)
{
    if (m_tray)
        m_historyAct->setVisible(available);
}

void TrayMenu::setUpdate(const QString& version)
{
    m_update = version;
    if (m_tray)
        m_updateAct->setVisible(true);
    updateTexts();
}

void TrayMenu::retranslateUi()
{
    updateTexts();
}

void TrayMenu::updateTexts()
{
    if (!m_tray)
        return;
    // The status text is the caller's; it is re-sent on the next change.
    m_tray->setToolTip(m_status.isEmpty() ? tr("TrackType")
                                          : tr("TrackType — %1").arg(m_status));
    m_showAct->setText(tr("Show / Hide"));
    m_dictateAct->setText(m_dictating ? tr("Stop Dictation") : tr("Start Dictation"));
    m_pauseAct->setText(m_paused ? tr("Resume Injecting") : tr("Pause Injecting"));
    m_undoAct->setText(tr("Undo Last Injection"));
    m_historyAct->setText(tr("Dictation History…"));
    m_updateAct->setText(tr("Get TrackType %1…").arg(m_update));
    m_settingsAct->setText(tr("Settings…"));
    m_quitAct->setText(tr("Quit TrackType"));
}
