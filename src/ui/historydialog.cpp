#include "historydialog.h"

#include "theme.h"
#include "transcripthistory.h"

#include <QClipboard>
#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QVBoxLayout>

HistoryDialog::HistoryDialog(TranscriptHistory* history, QWidget* parent)
    : QDialog(parent)
    , m_history(history)
    , m_list(new QListWidget)
    , m_copy(new QPushButton)
    , m_clear(new QPushButton)
    , m_close(new QPushButton)
{
    setStyleSheet(Theme::sheet("dialog-buttons") + Theme::sheet("settings"));
    resize(460, 340);

    m_list->setObjectName("history");
    m_list->setWordWrap(true);
    m_copy->setObjectName("copy");
    m_clear->setObjectName("clear");
    m_clear->setProperty("flat", true);
    m_copy->setDefault(true);

    auto* buttons = new QHBoxLayout;
    buttons->addWidget(m_clear);
    buttons->addStretch(1);
    buttons->addWidget(m_copy);
    buttons->addWidget(m_close);
    auto* root = new QVBoxLayout(this);
    root->addWidget(m_list);
    root->addLayout(buttons);

    connect(m_copy,  &QPushButton::clicked, this, &HistoryDialog::copySelected);
    connect(m_clear, &QPushButton::clicked, m_history, &TranscriptHistory::clear);
    connect(m_close, &QPushButton::clicked, this, &QDialog::close);
    connect(m_list, &QListWidget::itemSelectionChanged, this, [this]{
        m_copy->setEnabled(!m_list->selectedItems().isEmpty());
    });
    connect(m_history, &TranscriptHistory::changed, this, &HistoryDialog::showEntries);

    retranslateUi();
}

void HistoryDialog::showEntries()
{
    m_list->clear();
    for (const TranscriptHistory::Entry& e : m_history->entries()) {
        auto* item = new QListWidgetItem(
            QLocale().toString(e.time, QLocale::ShortFormat) + QLatin1Char('\n') + e.text, m_list);
        item->setData(Qt::UserRole, e.text);
    }
    const bool any = m_list->count() > 0;
    if (!any) {
        auto* none = new QListWidgetItem(tr("Nothing has been dictated yet."), m_list);
        none->setFlags(Qt::NoItemFlags);
    } else {
        m_list->setCurrentRow(0);
    }
    m_copy->setEnabled(any);
    m_clear->setEnabled(any);
}

void HistoryDialog::copySelected()
{
    const QList<QListWidgetItem*> selected = m_list->selectedItems();
    if (!selected.isEmpty())
        QGuiApplication::clipboard()->setText(selected.first()->data(Qt::UserRole).toString());
}

void HistoryDialog::changeEvent(QEvent* e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslateUi();
}

void HistoryDialog::retranslateUi()
{
    setWindowTitle(tr("Dictation History"));
    m_copy->setText(tr("Copy"));
    m_clear->setText(tr("Clear"));
    m_close->setText(tr("Close"));
    showEntries();
}
