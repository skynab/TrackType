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
    // Every call answers `result`.
    explicit RecordingKeyboard(QStringList* log, Result result = Result::Ok)
        : m_log(log), m_result(result) {}

    Result check() override { return m_result; }
    void requestPermission() override { *m_log << QStringLiteral("ask"); }
    Result typeUnicode(const QString& text) override
    {
        *m_log << QStringLiteral("type:") + text;
        return m_result;
    }
    Result pressPaste() override
    {
        *m_log << QStringLiteral("paste");
        return m_result;
    }
    Result tap(Key key, int count) override
    {
        *m_log << QStringLiteral("%1:%2")
                      .arg(key == Key::Backspace ? QStringLiteral("bs") : QStringLiteral("left"))
                      .arg(count);
        return m_result;
    }

private:
    QStringList* m_log;
    Result       m_result;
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
    void everyFailureIsExplained();
    void permissionIsAskedForOnlyWhenDictationStarts();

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

// Whatever was asked for, a keyboard that could not do it comes back as text
// to show, different for each reason; one that could, as none.
void TextInjectorTest::everyFailureIsExplained()
{
    using Result = KeyboardOutput::Result;
    QStringList seen;
    for (Result result : {Result::Ok, Result::NoPermission, Result::NoKeyboard, Result::Refused}) {
        TextInjector injector(std::make_unique<RecordingKeyboard>(&m_log, result));
        const QString why = injector.typingProblem();
        QCOMPARE(why.isEmpty(), result == Result::Ok);
        QVERIFY(!seen.contains(why));
        seen << why;

        QCOMPARE(injector.typeText(QStringLiteral("a")), why);
        QCOMPARE(injector.sendBackspaces(1), why);
        QCOMPARE(injector.moveCursorLeft(1), why);
        injector.setInjectionMode(InjectionMode::ClipboardPaste);
        QCOMPARE(injector.typeText(QStringLiteral("a")), why);

        // Nothing to do cannot fail.
        QCOMPARE(injector.typeText(QString()), QString());
        QCOMPARE(injector.sendBackspaces(0), QString());
        QCOMPARE(injector.moveCursorLeft(0), QString());
    }
}

void TextInjectorTest::permissionIsAskedForOnlyWhenDictationStarts()
{
    using Result = KeyboardOutput::Result;
    TextInjector denied(std::make_unique<RecordingKeyboard>(&m_log, Result::NoPermission));
    const QString why = denied.typingProblem();   // Settings only looks
    QVERIFY(m_log.isEmpty());
    QCOMPARE(denied.prepare(), why);
    QCOMPARE(m_log, QStringList{QStringLiteral("ask")});

    m_log.clear();   // nothing the user could grant
    TextInjector none(std::make_unique<RecordingKeyboard>(&m_log, Result::NoKeyboard));
    QVERIFY(!none.prepare().isEmpty());
    TextInjector fine(std::make_unique<RecordingKeyboard>(&m_log));
    QVERIFY(fine.prepare().isEmpty());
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
