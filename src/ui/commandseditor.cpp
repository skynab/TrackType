#include "commandseditor.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
// Translated in the "SettingsDialog" context, where these strings were before
// the editor had its own class, so the existing translations still apply.
// lupdate does not see through this function, so each text is marked for it
// with QT_TRANSLATE_NOOP.
QString trSettings(const char* text)
{
    return QCoreApplication::translate("SettingsDialog", text);
}

// Shows each cell in the direction of its own text.  In a right-to-left UI an
// output would otherwise read "n\" for "\n", and "(" for ")".
class OwnDirectionDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        // Still lined up with the column's header, on the side the UI starts from.
        option->displayAlignment =
            QStyle::visualAlignment(option->direction, option->displayAlignment) | Qt::AlignAbsolute;
        option->direction = option->text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight;
    }
};
} // namespace

CommandsEditor::CommandsEditor(QWidget* parent) : QWidget(parent)
{
    auto* lay = new QVBoxLayout(this);
    lay->setSpacing(6);

    m_table = new QTableWidget(0, 2);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setMaximumHeight(240);
    m_table->setItemDelegate(new OwnDirectionDelegate(m_table));
    lay->addWidget(m_table);

    auto* buttons = new QHBoxLayout;
    m_add    = new QPushButton;
    m_remove = new QPushButton;
    m_add->setProperty("flat", true);
    m_remove->setProperty("flat", true);
    buttons->addStretch(1);
    buttons->addWidget(m_add);
    buttons->addWidget(m_remove);
    lay->addLayout(buttons);

    connect(m_add, &QPushButton::clicked, this, [this]{
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem);
        m_table->setItem(row, 1, new QTableWidgetItem);
        m_table->editItem(m_table->item(row, 0));
    });
    connect(m_remove, &QPushButton::clicked, this, [this]{
        const int row = m_table->currentRow();
        if (row >= 0)
            m_table->removeRow(row);
    });

    retranslateUi();
}

void CommandsEditor::retranslateUi()
{
    m_table->setHorizontalHeaderLabels({trSettings(QT_TRANSLATE_NOOP("SettingsDialog", "Spoken phrase")),
                                        trSettings(QT_TRANSLATE_NOOP("SettingsDialog", "Output"))});
    m_add->setText(trSettings(QT_TRANSLATE_NOOP("SettingsDialog", "Add")));
    m_remove->setText(trSettings(QT_TRANSLATE_NOOP("SettingsDialog", "Remove")));
}

void CommandsEditor::setCommands(const QMap<QString, QString>& commands)
{
    m_table->setRowCount(0);
    for (auto it = commands.constBegin(); it != commands.constEnd(); ++it) {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(it.key()));
        m_table->setItem(row, 1, new QTableWidgetItem(escape(it.value())));
    }
}

QMap<QString, QString> CommandsEditor::commands() const
{
    QMap<QString, QString> out;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* phrase = m_table->item(row, 0);
        const QTableWidgetItem* output = m_table->item(row, 1);
        const QString key = phrase ? phrase->text().trimmed().toLower() : QString();
        if (key.isEmpty())
            continue;
        out.insert(key, output ? unescape(output->text()) : QString());
    }
    return out;
}

QString CommandsEditor::escape(const QString& output)
{
    QString e = output;
    e.replace('\\', QStringLiteral("\\\\"));
    e.replace('\n', QStringLiteral("\\n"));
    e.replace('\t', QStringLiteral("\\t"));
    return e;
}

QString CommandsEditor::unescape(const QString& shown)
{
    QString out;
    for (int i = 0; i < shown.size(); ++i) {
        if (shown.at(i) == '\\' && i + 1 < shown.size()) {
            const QChar n = shown.at(++i);
            if (n == 'n')      out += '\n';
            else if (n == 't') out += '\t';
            else               out += n;   // includes "\\" → "\"
        } else {
            out += shown.at(i);
        }
    }
    return out;
}
