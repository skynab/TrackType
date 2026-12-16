#include <QtTest>
#include <QDir>
#include <QSet>
#include "languages.h"

// The language tables the settings offer.  The UI list must name exactly the
// translations that exist (translations/tracktype_<code>.ts, which CMake
// embeds), so a language can be neither offered without its translation nor
// shipped without a way to pick it.
class LanguagesTest : public QObject
{
    Q_OBJECT

private slots:
    void uiStartsWithTheSourceLanguage();
    void uiMatchesTheTranslationFiles();
    void codesAreUniqueAndNamed_data();
    void codesAreUniqueAndNamed();
    void speechListLeavesAutoToTheDialog();
};

void LanguagesTest::uiStartsWithTheSourceLanguage()
{
    QVERIFY(!Languages::ui().isEmpty());
    QCOMPARE(Languages::ui().first().code, QString(Languages::kSourceUiLanguage));
}

void LanguagesTest::uiMatchesTheTranslationFiles()
{
    QDir dir(QStringLiteral(TT_TRANSLATIONS_DIR));
    QVERIFY2(dir.exists(), qPrintable(dir.path()));

    QSet<QString> files;
    const QStringList names = dir.entryList({QStringLiteral("tracktype_*.ts")}, QDir::Files);
    for (const QString& name : names)
        files.insert(name.mid(int(qstrlen("tracktype_"))).chopped(int(qstrlen(".ts"))));
    QVERIFY(!files.isEmpty());

    QSet<QString> listed;
    for (const Language& l : Languages::ui())
        if (l.code != QLatin1String(Languages::kSourceUiLanguage))
            listed.insert(l.code);

    const QSet<QString> noFile  = listed - files;
    const QSet<QString> notListed = files - listed;
    QVERIFY2(noFile.isEmpty(),
             qPrintable("In Languages::ui() without a .ts file: "
                        + QStringList(noFile.values()).join(", ")));
    QVERIFY2(notListed.isEmpty(),
             qPrintable(".ts file without an entry in Languages::ui(): "
                        + QStringList(notListed.values()).join(", ")));
}

void LanguagesTest::codesAreUniqueAndNamed_data()
{
    QTest::addColumn<int>("which");
    QTest::newRow("ui")     << 0;
    QTest::newRow("speech") << 1;
}

void LanguagesTest::codesAreUniqueAndNamed()
{
    QFETCH(int, which);
    const QList<Language>& list = which == 0 ? Languages::ui() : Languages::speech();
    QSet<QString> seen;
    for (const Language& l : list) {
        QVERIFY2(!l.code.isEmpty(), "empty code");
        QVERIFY2(!l.nativeName.isEmpty(), qPrintable(l.code));
        QVERIFY2(!seen.contains(l.code), qPrintable("duplicate: " + l.code));
        seen.insert(l.code);
    }
}

void LanguagesTest::speechListLeavesAutoToTheDialog()
{
    // "auto" is added by the dialog with a translated label, ahead of these.
    for (const Language& l : Languages::speech())
        QVERIFY(l.code != QLatin1String("auto"));
}

QTEST_APPLESS_MAIN(LanguagesTest)
#include "tst_languages.moc"
