#include <QtTest>
#include <QApplication>
#include <QPushButton>
#include <QTableWidget>
#include "commandseditor.h"

// The Settings dialog's voice-commands editor.  What it reads back is saved as
// the command map, so an output must survive being shown and read back exactly,
// control characters included.  Runs on the offscreen platform (see main()).
class CommandsEditorTest : public QObject
{
    Q_OBJECT

private slots:
    void escapeRoundTrips_data();
    void escapeRoundTrips();
    void controlCharactersAreShownEscaped();
    void commandsRoundTrip();
    void phrasesAreTrimmedAndLowerCased();
    void rowsWithoutPhraseAreDropped();
    void addAndRemoveRows();

private:
    static QTableWidget* table(CommandsEditor& e) { return e.findChild<QTableWidget*>(); }
    static QPushButton* button(CommandsEditor& e, const QString& text);
};

QPushButton* CommandsEditorTest::button(CommandsEditor& e, const QString& text)
{
    for (QPushButton* b : e.findChildren<QPushButton*>())
        if (b->text() == text)
            return b;
    return nullptr;
}

void CommandsEditorTest::escapeRoundTrips_data()
{
    QTest::addColumn<QString>("output");
    QTest::newRow("plain")             << QStringLiteral("hello");
    QTest::newRow("newline")           << QStringLiteral("\n");
    QTest::newRow("tab")               << QStringLiteral("a\tb");
    QTest::newRow("backslash")         << QStringLiteral("C:\\path");
    QTest::newRow("backslash then n")  << QStringLiteral("\\n");   // literal, not a newline
    QTest::newRow("caret marker")      << QStringLiteral("({|})");
    QTest::newRow("empty")             << QString();
}

void CommandsEditorTest::escapeRoundTrips()
{
    QFETCH(QString, output);
    QCOMPARE(CommandsEditor::unescape(CommandsEditor::escape(output)), output);
}

void CommandsEditorTest::controlCharactersAreShownEscaped()
{
    QCOMPARE(CommandsEditor::escape(QStringLiteral("a\nb\tc\\d")),
             QStringLiteral("a\\nb\\tc\\\\d"));

    CommandsEditor editor;
    editor.setCommands({{QStringLiteral("new line"), QStringLiteral("\n")}});
    QCOMPARE(table(editor)->item(0, 1)->text(), QStringLiteral("\\n"));
}

void CommandsEditorTest::commandsRoundTrip()
{
    const QMap<QString, QString> commands = {
        {QStringLiteral("new line"),      QStringLiteral("\n")},
        {QStringLiteral("open bracket"),  QStringLiteral("({|})")},
        {QStringLiteral("tab key"),       QStringLiteral("\t")},
        {QStringLiteral("backslash"),     QStringLiteral("\\")},
    };
    CommandsEditor editor;
    editor.setCommands(commands);
    QCOMPARE(editor.commands(), commands);
}

void CommandsEditorTest::phrasesAreTrimmedAndLowerCased()
{
    CommandsEditor editor;
    editor.setCommands({{QStringLiteral("  New Paragraph "), QStringLiteral("\n\n")}});
    const QMap<QString, QString> want = {{QStringLiteral("new paragraph"), QStringLiteral("\n\n")}};
    QCOMPARE(editor.commands(), want);
}

void CommandsEditorTest::rowsWithoutPhraseAreDropped()
{
    CommandsEditor editor;
    editor.setCommands({{QStringLiteral("   "), QStringLiteral("x")},
                        {QStringLiteral("period"), QStringLiteral(".")}});
    const QMap<QString, QString> want = {{QStringLiteral("period"), QStringLiteral(".")}};
    QCOMPARE(editor.commands(), want);
}

void CommandsEditorTest::addAndRemoveRows()
{
    CommandsEditor editor;
    editor.setCommands({{QStringLiteral("period"), QStringLiteral(".")}});
    QTableWidget* t = table(editor);
    QPushButton* add    = button(editor, QStringLiteral("Add"));
    QPushButton* remove = button(editor, QStringLiteral("Remove"));
    QVERIFY(add && remove);

    add->click();
    QCOMPARE(t->rowCount(), 2);
    QCOMPARE(editor.commands().size(), 1);   // the new row has no phrase yet

    t->item(1, 0)->setText(QStringLiteral("comma"));
    t->item(1, 1)->setText(QStringLiteral(","));
    QCOMPARE(editor.commands().value(QStringLiteral("comma")), QStringLiteral(","));

    t->setCurrentCell(0, 0);
    remove->click();
    QCOMPARE(t->rowCount(), 1);
    const QMap<QString, QString> want = {{QStringLiteral("comma"), QStringLiteral(",")}};
    QCOMPARE(editor.commands(), want);
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    CommandsEditorTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_commandseditor.moc"
