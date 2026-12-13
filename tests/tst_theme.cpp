#include <QtTest>
#include "theme.h"

// Unit tests for Theme::css: tokens become colours, a longer hyphenated name
// is never mistaken for a shorter one, and anything else is left alone.
class ThemeTest : public QObject
{
    Q_OBJECT

private slots:
    void replacesTokens();
    void hyphenatedNamesAreWholeTokens();
    void leavesOtherTextAlone();
    void unknownTokenIsKept();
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

void ThemeTest::primaryButtonsAreOrange()
{
    const QString css = Theme::primaryButtonCss();
    QVERIFY(css.contains(QStringLiteral("background: #FFA600;")));
    QVERIFY(!css.contains(QLatin1Char('@')));
}

QTEST_MAIN(ThemeTest)
#include "tst_theme.moc"
