#pragma once

#include <QMap>
#include <QString>
#include <QWidget>

class QPushButton;
class QTableWidget;

// The Settings dialog's voice-commands table: spoken phrase → output text, one
// row each, with Add and Remove buttons.
//
// Outputs are shown escaped so control characters can be seen and typed: a
// newline as \n, a tab as \t, a backslash as \\.
class CommandsEditor : public QWidget
{
    Q_OBJECT
public:
    explicit CommandsEditor(QWidget* parent = nullptr);

    // Replace the table's rows with `commands`.
    void setCommands(const QMap<QString, QString>& commands);

    // The table's commands.  Phrases are trimmed and lower-cased (they are
    // matched against lower-case transcripts); rows without a phrase are dropped.
    QMap<QString, QString> commands() const;

    // Set the header and button texts in the current UI language.
    void retranslateUi();

    // How an output is shown in the table, and back.
    static QString escape(const QString& output);
    static QString unescape(const QString& shown);

private:
    QTableWidget* m_table  = nullptr;
    QPushButton*  m_add    = nullptr;
    QPushButton*  m_remove = nullptr;
};
