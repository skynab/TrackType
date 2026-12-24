#pragma once

#include <QDialog>

QT_BEGIN_NAMESPACE
class QListWidget;
class QPushButton;
QT_END_NAMESPACE

class TranscriptHistory;

// The texts dictated lately (TranscriptHistory), newest first, to copy one back
// or clear them all.  Follows the history while open.  `history` is borrowed.
class HistoryDialog : public QDialog
{
    Q_OBJECT
public:
    explicit HistoryDialog(TranscriptHistory* history, QWidget* parent = nullptr);

protected:
    void changeEvent(QEvent* e) override;

private:
    void showEntries();
    void copySelected();
    void retranslateUi();

    TranscriptHistory* m_history;
    QListWidget*       m_list;
    QPushButton*       m_copy;
    QPushButton*       m_clear;
    QPushButton*       m_close;
};
