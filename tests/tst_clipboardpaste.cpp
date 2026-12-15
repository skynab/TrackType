#include <QtTest>
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>

#include "clipboardpaste.h"

// ClipboardPaste: paste mode must give the user their clipboard back, whole,
// however many pastes happen in a row.
//
// Runs on the offscreen platform (forced in main() below), whose clipboard
// lives in this process: the test never touches the real system clipboard.
class ClipboardPasteTest : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void restoresUsersClipboardAfterDelay();
    void burstOfPastesRestoresOriginal();
    void restoresEveryFormat();
    void leavesNewerClipboardAlone();
    void destructionRestoresAtOnce();
    void emptyClipboardStaysEmpty();

private:
    static constexpr int kDelayMs = 20;
    QClipboard* cb() const { return QGuiApplication::clipboard(); }
};

void ClipboardPasteTest::init()
{
    cb()->setText(QStringLiteral("user text"));
}

void ClipboardPasteTest::restoresUsersClipboardAfterDelay()
{
    ClipboardPaste paste(cb(), kDelayMs);
    paste.setText(QStringLiteral("dictated"));
    QCOMPARE(cb()->text(), QStringLiteral("dictated"));   // what Ctrl/Cmd+V pastes
    QVERIFY(paste.isRestorePending());

    QTRY_COMPARE(cb()->text(), QStringLiteral("user text"));
    QVERIFY(!paste.isRestorePending());
}

void ClipboardPasteTest::burstOfPastesRestoresOriginal()
{
    // The second paste comes while the first restore is still pending: it must
    // not save the first paste's text as "the user's clipboard".
    ClipboardPaste paste(cb(), kDelayMs);
    paste.setText(QStringLiteral("one"));
    paste.setText(QStringLiteral("two"));
    QCOMPARE(cb()->text(), QStringLiteral("two"));

    QTRY_COMPARE(cb()->text(), QStringLiteral("user text"));
    QTest::qWait(3 * kDelayMs);   // and no later restore puts "one" back
    QCOMPARE(cb()->text(), QStringLiteral("user text"));
}

void ClipboardPasteTest::restoresEveryFormat()
{
    auto* mime = new QMimeData;
    mime->setText(QStringLiteral("plain"));
    mime->setHtml(QStringLiteral("<b>rich</b>"));
    mime->setData(QStringLiteral("application/x-tracktype-test"), QByteArray("\x01\x02", 2));
    cb()->setMimeData(mime);   // the clipboard owns it

    ClipboardPaste paste(cb(), kDelayMs);
    paste.setText(QStringLiteral("dictated"));
    QTRY_VERIFY(!paste.isRestorePending());

    const QMimeData* back = cb()->mimeData();
    QVERIFY(back);
    QCOMPARE(back->text(), QStringLiteral("plain"));
    QCOMPARE(back->html(), QStringLiteral("<b>rich</b>"));
    QCOMPARE(back->data(QStringLiteral("application/x-tracktype-test")), QByteArray("\x01\x02", 2));
}

void ClipboardPasteTest::leavesNewerClipboardAlone()
{
    ClipboardPaste paste(cb(), kDelayMs);
    paste.setText(QStringLiteral("dictated"));
    cb()->setText(QStringLiteral("copied meanwhile"));   // the user copies something

    QTRY_VERIFY(!paste.isRestorePending());
    QCOMPARE(cb()->text(), QStringLiteral("copied meanwhile"));
}

void ClipboardPasteTest::destructionRestoresAtOnce()
{
    {
        ClipboardPaste paste(cb(), 60 * 1000);   // far longer than the test
        paste.setText(QStringLiteral("dictated"));
    }   // e.g. quitting right after a paste
    QCOMPARE(cb()->text(), QStringLiteral("user text"));
}

void ClipboardPasteTest::emptyClipboardStaysEmpty()
{
    cb()->clear();
    ClipboardPaste paste(cb(), kDelayMs);
    paste.setText(QStringLiteral("dictated"));
    QTRY_VERIFY(!paste.isRestorePending());
    QCOMPARE(cb()->text(), QString());
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    ClipboardPasteTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_clipboardpaste.moc"
