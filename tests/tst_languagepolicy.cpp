#include <QtTest>
#include "languagepolicy.h"

// Unit tests for LanguagePolicy: fixed languages pass through; "auto" detects
// once per session and locks, falling back to the previous session's language
// when a detection is short or uncertain.
class LanguagePolicyTest : public QObject
{
    Q_OBJECT

private slots:
    void fixedSettingNeverDetects();
    void autoStartsUnknown();
    void longConfidentDetectionLocks();
    void lockLastsUntilSessionEnds();
    void shortUncertainDetectionFallsBack();
    void shortConfidentDetectionIsUsedWithoutLocking();
    void longUncertainDetectionDoesNotLock();
    void firstEverDetectionIsUsedEvenIfUncertain();
    void failedDetectionFallsBack();
    void changingTheSettingEndsTheLock();
};

void LanguagePolicyTest::fixedSettingNeverDetects()
{
    LanguagePolicy p;
    p.setSetting("fr");
    QVERIFY(!p.isAuto());
    QVERIFY(!p.needsDetection());
    QCOMPARE(p.current(), QStringLiteral("fr"));
    QCOMPARE(p.chooseForFinal("de", 0.99f, 5000), QStringLiteral("fr"));
}

void LanguagePolicyTest::autoStartsUnknown()
{
    LanguagePolicy p;
    p.setSetting("auto");
    QVERIFY(p.needsDetection());
    QVERIFY(p.current().isEmpty());   // caller lets whisper detect previews
    LanguagePolicy q;
    q.setSetting(QString());          // empty means auto too
    QVERIFY(q.isAuto());
}

void LanguagePolicyTest::longConfidentDetectionLocks()
{
    LanguagePolicy p;
    p.setSetting("auto");
    QCOMPARE(p.chooseForFinal("en", 0.99f, 2000), QStringLiteral("en"));
    QVERIFY(p.isLocked());
    QVERIFY(!p.needsDetection());
    QCOMPARE(p.current(), QStringLiteral("en"));
}

void LanguagePolicyTest::lockLastsUntilSessionEnds()
{
    LanguagePolicy p;
    p.setSetting("auto");
    p.chooseForFinal("en", 0.99f, 2000);
    // A later, odd detection in the same session cannot flip it.
    QCOMPARE(p.chooseForFinal("cy", 0.9f, 3000), QStringLiteral("en"));
    p.endSession();
    QVERIFY(!p.isLocked());
    QVERIFY(p.needsDetection());
    QCOMPARE(p.current(), QStringLiteral("en"));   // previous session's, as fallback
    // The next session may be in another language.
    QCOMPARE(p.chooseForFinal("fr", 0.97f, 1500), QStringLiteral("fr"));
    QCOMPARE(p.current(), QStringLiteral("fr"));
}

void LanguagePolicyTest::shortUncertainDetectionFallsBack()
{
    LanguagePolicy p;
    p.setSetting("auto");
    p.chooseForFinal("en", 0.99f, 2000);
    p.endSession();
    // "Nope." misheard as Polish at 0.6: use the previous session's English.
    QCOMPARE(p.chooseForFinal("pl", 0.6f, 300), QStringLiteral("en"));
    QVERIFY(!p.isLocked());
}

void LanguagePolicyTest::shortConfidentDetectionIsUsedWithoutLocking()
{
    LanguagePolicy p;
    p.setSetting("auto");
    p.chooseForFinal("en", 0.99f, 2000);
    p.endSession();
    QCOMPARE(p.chooseForFinal("fr", 0.95f, 400), QStringLiteral("fr"));
    QVERIFY(!p.isLocked());   // too little speech to commit the session
}

void LanguagePolicyTest::longUncertainDetectionDoesNotLock()
{
    LanguagePolicy p;
    p.setSetting("auto");
    p.chooseForFinal("en", 0.99f, 2000);
    p.endSession();
    QCOMPARE(p.chooseForFinal("nn", 0.3f, 4000), QStringLiteral("en"));
    QVERIFY(!p.isLocked());
}

void LanguagePolicyTest::firstEverDetectionIsUsedEvenIfUncertain()
{
    // Nothing to fall back on yet: whisper's best guess is all there is.
    LanguagePolicy p;
    p.setSetting("auto");
    QCOMPARE(p.chooseForFinal("es", 0.4f, 300), QStringLiteral("es"));
    QVERIFY(!p.isLocked());
}

void LanguagePolicyTest::failedDetectionFallsBack()
{
    LanguagePolicy p;
    p.setSetting("auto");
    QVERIFY(p.chooseForFinal(QString(), 0.0f, 2000).isEmpty());
    p.chooseForFinal("de", 0.99f, 2000);
    p.endSession();
    QCOMPARE(p.chooseForFinal(QString(), 0.0f, 2000), QStringLiteral("de"));
}

void LanguagePolicyTest::changingTheSettingEndsTheLock()
{
    LanguagePolicy p;
    p.setSetting("auto");
    p.chooseForFinal("en", 0.99f, 2000);
    p.setSetting("ja");
    QCOMPARE(p.current(), QStringLiteral("ja"));
    p.setSetting("auto");
    QVERIFY(p.needsDetection());
}

QTEST_APPLESS_MAIN(LanguagePolicyTest)
#include "tst_languagepolicy.moc"
