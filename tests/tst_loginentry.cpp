#include <QtTest>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include "loginentry.h"

// What launching at login writes on macOS and Linux, on whichever OS the test
// runs: the program it starts, the entry files read back the way the OS reads
// them, and the files written to a temporary folder.  Nothing is registered.

namespace {

// The program in `entry`'s Exec= line, undoing what the Desktop Entry
// Specification says a reader undoes: the value's escapes, then the quotes.
QString execProgram(const QByteArray& entry)
{
    QString value;
    for (const QByteArray& line : entry.split('\n'))
        if (line.startsWith("Exec="))
            value = QString::fromUtf8(line.mid(5));
    value.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));

    if (value.size() < 2 || !value.startsWith('"') || !value.endsWith('"'))
        return QStringLiteral("not quoted: ") + value;
    QString program;
    for (qsizetype i = 1; i < value.size() - 1; ++i) {
        if (value[i] == '\\' || value[i] == '%')
            ++i;   // "\x" is x, "%%" is %
        program += value[i];
    }
    return program;
}

// The text of every <string> in `plist`, or none if it is not valid XML.
QStringList plistStrings(const QByteArray& plist)
{
    QStringList out;
    QXmlStreamReader xml(plist);
    while (!xml.atEnd())
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("string"))
            out << xml.readElementText();
    return xml.hasError() ? QStringList{} : out;
}

} // namespace

class LoginEntryTest : public QObject
{
    Q_OBJECT

private slots:
    void programIsTheAppImageOnlyInsideIt();
    void translocatedCopyIsRecognized();
    void entriesNameTheProgramExactly_data();
    void entriesNameTheProgramExactly();
    void execIsEscapedAsTheSpecificationSays();
    void fileIsWrittenOnceAndRemoved();
    void failuresSayWhy();
};

void LoginEntryTest::programIsTheAppImageOnlyInsideIt()
{
    const QString image = QStringLiteral("/home/me/TrackType-Linux.AppImage");
    const QString mount = QStringLiteral("/tmp/.mount_TrackTAb12");
    const QString inside = mount + QStringLiteral("/usr/bin/TrackType");
    const QString installed = QStringLiteral("/usr/bin/TrackType");

    QCOMPARE(LoginEntry::program(inside, image, mount), image);
    QCOMPARE(LoginEntry::program(inside, image, mount + '/'), image);
    QCOMPARE(LoginEntry::program(installed, QString(), QString()), installed);
    // Started from a terminal that is an AppImage itself.
    QCOMPARE(LoginEntry::program(installed, QStringLiteral("/opt/Term.AppImage"),
                                 QStringLiteral("/tmp/.mount_Term")), installed);
    // A folder that only starts with the same characters.
    QCOMPARE(LoginEntry::program(mount + QStringLiteral("x/TrackType"), image, mount),
             mount + QStringLiteral("x/TrackType"));
}

void LoginEntryTest::translocatedCopyIsRecognized()
{
    QVERIFY(LoginEntry::isTranslocated(QStringLiteral(
        "/private/var/folders/ab/cd/T/AppTranslocation/0A1B/d/TrackType.app/Contents/MacOS/TrackType")));
    QVERIFY(!LoginEntry::isTranslocated(QStringLiteral(
        "/Applications/TrackType.app/Contents/MacOS/TrackType")));
}

void LoginEntryTest::entriesNameTheProgramExactly_data()
{
    QTest::addColumn<QString>("program");
    QTest::newRow("plain")     << QStringLiteral("/usr/bin/TrackType");
    QTest::newRow("space")     << QStringLiteral("/home/me/My Apps/TrackType");
    QTest::newRow("markup")    << QStringLiteral("/Users/me/R&D <new>/TrackType");
    QTest::newRow("quotes")    << QStringLiteral("/home/me/\"it's\"/TrackType");
    QTest::newRow("shell")     << QStringLiteral("/home/me/$HOME `x`/TrackType");
    QTest::newRow("backslash") << QStringLiteral("/home/me/a\\b/TrackType");
    QTest::newRow("percent")   << QStringLiteral("/home/me/100%f/TrackType");
    QTest::newRow("unicode")   << QString::fromUtf8("/home/josé/アプリ/TrackType");
}

void LoginEntryTest::entriesNameTheProgramExactly()
{
    QFETCH(QString, program);
    QCOMPARE(execProgram(LoginEntry::desktopEntry(program)), program);
    QCOMPARE(plistStrings(LoginEntry::launchAgent(QStringLiteral("com.example.app"), program)),
             (QStringList{QStringLiteral("com.example.app"), program}));
}

// Against the specification's own rules, not only our reading back: "$" is
// written as "\\$" and "\" as "\\\\".
void LoginEntryTest::execIsEscapedAsTheSpecificationSays()
{
    QVERIFY(LoginEntry::desktopEntry(QStringLiteral("/a b/$c\\d"))
                .contains("\nExec=\"/a b/\\\\$c\\\\\\\\d\"\n"));
}

void LoginEntryTest::fileIsWrittenOnceAndRemoved()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("new folder/entry"));
    const auto contents = [&]{
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };

    QCOMPARE(LoginEntry::removeFile(path), QString());   // nothing there is no failure
    QCOMPARE(LoginEntry::writeFile(path, "one"), QString());
    QCOMPARE(contents(), QByteArray("one"));
    QCOMPARE(LoginEntry::writeFile(path, "two"), QString());   // a stale entry is replaced
    QCOMPARE(contents(), QByteArray("two"));

    // Unchanged: left alone, so the OS does not see a new login item each launch.
    const QDateTime old = QDateTime::currentDateTime().addDays(-1);
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(old, QFileDevice::FileModificationTime));
    }
    QCOMPARE(LoginEntry::writeFile(path, "two"), QString());
    QVERIFY(QFileInfo(path).lastModified().secsTo(old) < 5
            && old.secsTo(QFileInfo(path).lastModified()) < 5);

    QCOMPARE(LoginEntry::removeFile(path), QString());
    QVERIFY(!QFile::exists(path));
}

void LoginEntryTest::failuresSayWhy()
{
    QTemporaryDir dir;
    // A file where a folder is needed: refused on every OS, even for root.
    QFile blocker(dir.filePath(QStringLiteral("file")));
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.close();
    const QString error = LoginEntry::writeFile(dir.filePath(QStringLiteral("file/entry")), "x");
    QVERIFY(error.contains(QStringLiteral("entry")));

    // A folder is not a file that can be removed.
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("folder/inside")));
    QVERIFY(!LoginEntry::removeFile(dir.filePath(QStringLiteral("folder"))).isEmpty());
}

QTEST_GUILESS_MAIN(LoginEntryTest)
#include "tst_loginentry.moc"
