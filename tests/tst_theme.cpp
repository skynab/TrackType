#include <QtTest>
#include <QDirIterator>
#include "theme.h"

// Unit tests for Theme::css: tokens become colours, a longer hyphenated name
// is never mistaken for a shorter one, and anything else is left alone.  And
// the app's style sheets (styles/*.qss, embedded from resources.qrc): every
// one loads, and every colour in it is a known token.
class ThemeTest : public QObject
{
    Q_OBJECT

private slots:
    void replacesTokens();
    void hyphenatedNamesAreWholeTokens();
    void leavesOtherTextAlone();
    void unknownTokenIsKept();
    void everySheetLoadsWithKnownTokens();
    void missingSheetIsEmpty();
    void primaryButtonsAreOrange();
};

void ThemeTest::replacesTokens()
{
    QCOMPARE(Theme::css("QLabel { color: @accent; background: @surface; }"),
             QStringLiteral("QLabel { color: #FFA600; background: #1A1A1A; }"));
}

void ThemeTest::hyphenatedNamesAreWholeTokens()
{
    QCOMPARE(Theme::css("@accent-hover @accent @flat-button-hover;"),
             QStringLiteral("#FFB833 #FFA600 #4D4D4D;"));
}

void ThemeTest::leavesOtherTextAlone()
{
    const char* sheet = "#titleBar { image: url(:/icons/toggle_on.svg); margin: -5px 0; }";
    QCOMPARE(Theme::css(sheet), QString::fromUtf8(sheet));
}

void ThemeTest::unknownTokenIsKept()
{
    QTest::ignoreMessage(QtWarningMsg, "Theme: unknown colour token '@nope'");
    QCOMPARE(Theme::css("color: @nope;"), QStringLiteral("color: @nope;"));
}

void ThemeTest::everySheetLoadsWithKnownTokens()
{
    QStringList names;
    for (QDirIterator it(QStringLiteral(":/styles"), {QStringLiteral("*.qss")}); it.hasNext();)
        names << QFileInfo(it.next()).completeBaseName();
    names.sort();
    const QStringList expected = {"dialog-buttons", "preview", "settings", "toolbar", "tray-menu"};
    QCOMPARE(names, expected);

    for (const QString& name : names) {
        const QString css = Theme::sheet(qPrintable(name));
        QVERIFY2(!css.isEmpty(), qPrintable(name));
        // An unknown token would be left in as "@name" (and logged).
        QVERIFY2(!css.contains(QLatin1Char('@')), qPrintable(name));
        // Braces balance: a sheet Qt would not choke on halfway through.
        QCOMPARE(css.count(QLatin1Char('{')), css.count(QLatin1Char('}')));
    }
}

void ThemeTest::missingSheetIsEmpty()
{
    QTest::ignoreMessage(QtWarningMsg, "Theme: no style sheet :/styles/nope.qss");
    QVERIFY(Theme::sheet("nope").isEmpty());
}

void ThemeTest::primaryButtonsAreOrange()
{
    const QString css = Theme::sheet("dialog-buttons");
    QVERIFY(css.contains(QStringLiteral("background: #FFA600;")));
    QVERIFY(!css.contains(QLatin1Char('@')));
}

QTEST_MAIN(ThemeTest)
#include "tst_theme.moc"
