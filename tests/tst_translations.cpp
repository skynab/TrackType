#include <QtTest>
#include <QDir>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QXmlStreamReader>

// The translation files against the source: lupdate, run on src/ as it is now,
// says which texts there are, and every translations/tracktype_<code>.ts must
// have each one, translated.  A translation still marked "unfinished" counts:
// the app shows it, and Qt Linguist lists it for review.
class TranslationsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void everyTextIsTranslated_data();
    void everyTextIsTranslated();

private:
    // "context: text" → translation, leaving out texts no longer in the source.
    using Texts = QMap<QString, QString>;
    static Texts read(const QString& path);
    // The %1, %2 ... in `text`, sorted.
    static QStringList placeholders(const QString& text);

    Texts m_source;
};

TranslationsTest::Texts TranslationsTest::read(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    Texts texts;
    QXmlStreamReader xml(&file);
    QString context, source, comment, translation;
    bool gone = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            if (xml.name() == QLatin1String("message")) {
                source.clear();
                comment.clear();
                translation.clear();
                gone = false;
            } else if (xml.name() == QLatin1String("name")) {
                context = xml.readElementText();
            } else if (xml.name() == QLatin1String("source")) {
                source = xml.readElementText();
            } else if (xml.name() == QLatin1String("comment")) {
                comment = xml.readElementText();
            } else if (xml.name() == QLatin1String("translation")) {
                const auto type = xml.attributes().value(QLatin1String("type"));
                gone = type == QLatin1String("vanished") || type == QLatin1String("obsolete");
                translation = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("message") && !gone) {
            texts.insert(context + QStringLiteral(": ") + source
                             + (comment.isEmpty() ? QString() : QStringLiteral(" // ") + comment),
                         translation);
        }
    }
    return xml.hasError() ? Texts{} : texts;
}

QStringList TranslationsTest::placeholders(const QString& text)
{
    static const QRegularExpression number(QStringLiteral("%\\d+"));
    QStringList found;
    for (auto it = number.globalMatch(text); it.hasNext(); )
        found << it.next().captured();
    found.sort();
    return found;
}

void TranslationsTest::initTestCase()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString ts = dir.filePath(QStringLiteral("source.ts"));
    QProcess lupdate;
    lupdate.setProcessChannelMode(QProcess::MergedChannels);
    lupdate.start(QStringLiteral(TT_LUPDATE),
                  {QStringLiteral("-silent"), QStringLiteral("-extensions"), QStringLiteral("cpp,h"),
                   QStringLiteral(TT_SOURCE_DIR), QStringLiteral("-ts"), ts});
    QVERIFY2(lupdate.waitForFinished() && lupdate.exitStatus() == QProcess::NormalExit
                 && lupdate.exitCode() == 0,
             qPrintable(lupdate.errorString() + QLatin1Char('\n')
                        + QString::fromLocal8Bit(lupdate.readAll())));
    m_source = read(ts);
    QVERIFY(m_source.contains(QStringLiteral("SettingsDialog: Speech model:")));
    // Translated through a function of its own, which hides a text from lupdate
    // unless it is marked (commandseditor.cpp).
    QVERIFY(m_source.contains(QStringLiteral("SettingsDialog: Spoken phrase")));
}

void TranslationsTest::everyTextIsTranslated_data()
{
    QTest::addColumn<QString>("path");
    const QDir dir(QStringLiteral(TT_TRANSLATIONS_DIR));
    const QStringList names = dir.entryList({QStringLiteral("tracktype_*.ts")}, QDir::Files);
    QVERIFY(!names.isEmpty());
    for (const QString& name : names)
        QTest::newRow(qPrintable(name)) << dir.filePath(name);
}

void TranslationsTest::everyTextIsTranslated()
{
    QFETCH(QString, path);
    const Texts texts = read(path);
    QVERIFY2(!texts.isEmpty(), "not a readable .ts file");

    QStringList wrong;
    for (auto it = m_source.constBegin(); it != m_source.constEnd(); ++it) {
        if (!texts.contains(it.key()))
            wrong << QStringLiteral("not in the file (build update_translations): ") + it.key();
        else if (texts.value(it.key()).trimmed().isEmpty())
            wrong << QStringLiteral("not translated: ") + it.key();
        else if (placeholders(texts.value(it.key())) != placeholders(it.key()))
            wrong << QStringLiteral("other %1, %2 ... than the text: ") + it.key();
    }
    QVERIFY2(wrong.isEmpty(), qPrintable(QLatin1Char('\n') + wrong.join(QLatin1Char('\n'))));
}

QTEST_GUILESS_MAIN(TranslationsTest)
#include "tst_translations.moc"
