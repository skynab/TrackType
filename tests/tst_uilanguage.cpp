#include <QtTest>
#include <QGuiApplication>
#include <QTranslator>

#include "uilanguage.h"

// UiLanguage with stand-in translators: exactly one language is shown at a
// time, previews come and go without changing the language in use, and
// English is no translator at all.
namespace {

// Translates "Hello" to "<lang>:Hello"; anything else is left alone.
class FakeTranslator : public QTranslator
{
public:
    explicit FakeTranslator(const QString& lang) : m_lang(lang) {}

    QString translate(const char*, const char* source, const char*, int) const override
    {
        return QByteArray(source) == "Hello" ? m_lang + QStringLiteral(":Hello") : QString();
    }
    bool isEmpty() const override { return false; }

private:
    QString m_lang;
};

QString hello()
{
    return QCoreApplication::translate("Test", "Hello");
}

} // namespace

class UiLanguageTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_loads.clear(); }

    void startsInEnglishWithNoTranslator();
    void setLanguageShowsIt();
    void switchingReplacesTheTranslator();
    void englishPreviewShowsEnglish();
    void previewThenCommitKeepsTheTranslator();
    void endPreviewWithoutPreviewDoesNothing();
    void missingTranslationShowsEnglish();
    void destructionRemovesTheTranslator();
    void languageSetsTheLayoutDirection();

private:
    UiLanguage::Loader loader()
    {
        return [this](const QString& lang) -> std::unique_ptr<QTranslator> {
            m_loads << lang;
            if (lang == QLatin1String("xx"))
                return nullptr;   // no translation file
            return std::make_unique<FakeTranslator>(lang);
        };
    }

    QStringList m_loads;   // every language the loader was asked for
};

void UiLanguageTest::startsInEnglishWithNoTranslator()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    QCOMPARE(ui.language(), QStringLiteral("en"));
    ui.setLanguage(QStringLiteral("en"));
    QCOMPARE(hello(), QStringLiteral("Hello"));
    QVERIFY(m_loads.isEmpty());
}

void UiLanguageTest::setLanguageShowsIt()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    ui.setLanguage(QStringLiteral("fr"));
    QCOMPARE(ui.language(), QStringLiteral("fr"));
    QCOMPARE(hello(), QStringLiteral("fr:Hello"));
}

void UiLanguageTest::switchingReplacesTheTranslator()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    ui.setLanguage(QStringLiteral("fr"));
    ui.setLanguage(QStringLiteral("ja"));
    QCOMPARE(hello(), QStringLiteral("ja:Hello"));
    ui.setLanguage(QStringLiteral("en"));
    QCOMPARE(hello(), QStringLiteral("Hello"));   // fr is not left behind
}

// The case the old code had to work around: previewing English while another
// language is in use must show English, not the language in use.
void UiLanguageTest::englishPreviewShowsEnglish()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    ui.setLanguage(QStringLiteral("fr"));

    ui.preview(QStringLiteral("ja"));
    QCOMPARE(hello(), QStringLiteral("ja:Hello"));
    ui.preview(QStringLiteral("en"));
    QCOMPARE(hello(), QStringLiteral("Hello"));
    QCOMPARE(ui.shown(), QStringLiteral("en"));
    QCOMPARE(ui.language(), QStringLiteral("fr"));

    ui.endPreview();   // Cancel
    QCOMPARE(hello(), QStringLiteral("fr:Hello"));
    QCOMPARE(ui.shown(), QStringLiteral("fr"));
}

void UiLanguageTest::previewThenCommitKeepsTheTranslator()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    ui.setLanguage(QStringLiteral("fr"));
    ui.preview(QStringLiteral("ja"));
    ui.setLanguage(QStringLiteral("ja"));   // OK
    QCOMPARE(m_loads, (QStringList{"fr", "ja"}));   // ja not loaded twice
    QCOMPARE(hello(), QStringLiteral("ja:Hello"));

    ui.endPreview();   // nothing left to end
    QCOMPARE(hello(), QStringLiteral("ja:Hello"));
}

void UiLanguageTest::endPreviewWithoutPreviewDoesNothing()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    ui.setLanguage(QStringLiteral("fr"));
    ui.endPreview();
    QCOMPARE(m_loads, QStringList{"fr"});
    QCOMPARE(hello(), QStringLiteral("fr:Hello"));
}

void UiLanguageTest::missingTranslationShowsEnglish()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    ui.setLanguage(QStringLiteral("fr"));
    ui.setLanguage(QStringLiteral("xx"));
    QCOMPARE(hello(), QStringLiteral("Hello"));
}

void UiLanguageTest::destructionRemovesTheTranslator()
{
    {
        UiLanguage ui(QCoreApplication::instance(), loader());
        ui.setLanguage(QStringLiteral("fr"));
        QCOMPARE(hello(), QStringLiteral("fr:Hello"));
    }
    QCOMPARE(hello(), QStringLiteral("Hello"));
}

void UiLanguageTest::languageSetsTheLayoutDirection()
{
    UiLanguage ui(QCoreApplication::instance(), loader());
    ui.setLanguage(QStringLiteral("en"));
    QCOMPARE(QGuiApplication::layoutDirection(), Qt::LeftToRight);
    ui.preview(QStringLiteral("ar"));
    QCOMPARE(QGuiApplication::layoutDirection(), Qt::RightToLeft);
    ui.endPreview();
    QCOMPARE(QGuiApplication::layoutDirection(), Qt::LeftToRight);
    ui.setLanguage(QStringLiteral("ur"));
    QCOMPARE(QGuiApplication::layoutDirection(), Qt::RightToLeft);
    ui.setLanguage(QStringLiteral("zh_CN"));
    QCOMPARE(QGuiApplication::layoutDirection(), Qt::LeftToRight);

    // No translation: English is shown, so its direction too.
    UiLanguage none(QCoreApplication::instance(),
                    [](const QString&){ return std::unique_ptr<QTranslator>(); });
    none.setLanguage(QStringLiteral("ar"));
    QCOMPARE(QGuiApplication::layoutDirection(), Qt::LeftToRight);
}

QTEST_MAIN(UiLanguageTest)
#include "tst_uilanguage.moc"
