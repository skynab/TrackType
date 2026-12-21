#include <QtTest>
#include <QClipboard>
#include <QGuiApplication>

#include "textinjector.h"

// TextInjector over a KeyboardOutput that records what it was asked to press:
// which mode types how, and which key presses reach the OS.  Runs on the
// offscreen platform (forced in main() below), whose clipboard lives in this
// process, so the real system clipboard is never touched.

namespace {

class RecordingKeyboard : public KeyboardOutput
{
public:
    explicit RecordingKeyboard(QStringList* log) : m_log(log) {}

    void typeUnicode(const QString& text) override { *m_log << QStringLiteral("type:") + text; }
    void pressPaste() override                     { *m_log << QStringLiteral("paste"); }
    void tap(Key key, int count) override
    {
        *m_log << QStringLiteral("%1:%2")
                      .arg(key == Key::Backspace ? QStringLiteral("bs") : QStringLiteral("left"))
                      .arg(count);
    }

private:
    QStringList* m_log;
};

} // namespace

class TextInjectorTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void typeModeTypesEachCharacter();
    void pasteModePutsTheTextOnTheClipboardThenPastes();
    void emptyTextPressesNothing();
    void backspacesAndArrowsAreKeysInEitherMode();
    void noKeysForNoCount();

private:
    QStringList m_log;
};

void TextInjectorTest::init()
{
    m_log.clear();
    QGuiApplication::clipboard()->setText(QStringLiteral("the user's"));
}

void TextInjectorTest::typeModeTypesEachCharacter()
{
    TextInjector injector(std::make_unique<RecordingKeyboard>(&m_log));
    QCOMPARE(injector.injectionMode(), InjectionMode::Type);
    injector.typeText(QStringLiteral("héllo 👋"));
    QCOMPARE(m_log, QStringList{QStringLiteral("type:héllo 👋")});
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("the user's"));
}

void TextInjectorTest::pasteModePutsTheTextOnTheClipboardThenPastes()
{
    TextInjector injector(std::make_unique<RecordingKeyboard>(&m_log));
    injector.setInjectionMode(InjectionMode::ClipboardPaste);
    injector.typeText(QStringLiteral("dictated"));
    QCOMPARE(m_log, QStringList{QStringLiteral("paste")});
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("dictated"));
    // ClipboardPaste gives the user's clipboard back afterwards (its own test
    // covers how).
    QTRY_COMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("the user's"));
}

void TextInjectorTest::emptyTextPressesNothing()
{
    TextInjector injector(std::make_unique<RecordingKeyboard>(&m_log));
    injector.typeText(QString());
    injector.setInjectionMode(InjectionMode::ClipboardPaste);
    injector.typeText(QString());
    QVERIFY(m_log.isEmpty());
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("the user's"));
}

void TextInjectorTest::backspacesAndArrowsAreKeysInEitherMode()
{
    TextInjector injector(std::make_unique<RecordingKeyboard>(&m_log));
    injector.sendBackspaces(3);
    injector.moveCursorLeft(1);
    injector.setInjectionMode(InjectionMode::ClipboardPaste);
    injector.sendBackspaces(2);
    QCOMPARE(m_log, (QStringList{QStringLiteral("bs:3"), QStringLiteral("left:1"),
                                 QStringLiteral("bs:2")}));
}

void TextInjectorTest::noKeysForNoCount()
{
    TextInjector injector(std::make_unique<RecordingKeyboard>(&m_log));
    injector.sendBackspaces(0);
    injector.sendBackspaces(-2);
    injector.moveCursorLeft(0);
    QVERIFY(m_log.isEmpty());
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    TextInjectorTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_textinjector.moc"
