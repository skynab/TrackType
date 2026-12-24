#include <QtTest>
#include <QFile>
#include <QTemporaryDir>

#include "transcripthistory.h"

class TranscriptHistoryTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_path = m_dir.filePath(QStringLiteral("sub%1/history.json").arg(++m_count)); }

    void nothingIsKeptWhileDisabled();
    void newestFirstAndLoadedAgain();
    void oldestAreDropped();
    void turningOffDeletesTheFile();
    void damagedFileIsEmpty();

private:
    QTemporaryDir m_dir;
    QString       m_path;
    int           m_count = 0;
};

void TranscriptHistoryTest::nothingIsKeptWhileDisabled()
{
    TranscriptHistory h;
    h.setFile(m_path);
    h.add(QStringLiteral("secret"));
    QVERIFY(h.entries().isEmpty());
    QVERIFY(!QFile::exists(m_path));
}

void TranscriptHistoryTest::newestFirstAndLoadedAgain()
{
    {
        TranscriptHistory h;
        h.setFile(m_path);
        h.setEnabled(true);
        h.add(QStringLiteral(" One. "));
        h.add(QStringLiteral("\n"));   // a voice command, not a text
        h.add(QStringLiteral("Zwei \u00FC"));
    }
#ifndef Q_OS_WIN
    const auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther;
    QVERIFY(!(QFile::permissions(m_path) & others));
#endif
    TranscriptHistory h;
    h.setEnabled(true);
    h.setFile(m_path);
    QCOMPARE(h.entries().size(), 2);
    QCOMPARE(h.entries().at(0).text, QStringLiteral("Zwei \u00FC"));
    QCOMPARE(h.entries().at(1).text, QStringLiteral("One."));
    QVERIFY(h.entries().at(0).time.isValid());
}

void TranscriptHistoryTest::oldestAreDropped()
{
    TranscriptHistory h;
    h.setEnabled(true);
    for (int i = 0; i <= TranscriptHistory::kMaxEntries; ++i)
        h.add(QString::number(i));
    QCOMPARE(h.entries().size(), TranscriptHistory::kMaxEntries);
    QCOMPARE(h.entries().last().text, QStringLiteral("1"));
}

void TranscriptHistoryTest::turningOffDeletesTheFile()
{
    TranscriptHistory h;
    h.setEnabled(true);
    h.setFile(m_path);
    h.add(QStringLiteral("One"));
    QVERIFY(QFile::exists(m_path));
    h.setEnabled(false);
    QVERIFY(h.entries().isEmpty());
    QVERIFY(!QFile::exists(m_path));
}

void TranscriptHistoryTest::damagedFileIsEmpty()
{
    const QString path = m_dir.filePath(QStringLiteral("damaged.json"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("[{\"text\": 5}, 3, {\"te");
    f.close();
    TranscriptHistory h;
    h.setEnabled(true);
    h.setFile(path);
    QVERIFY(h.entries().isEmpty());
}

QTEST_GUILESS_MAIN(TranscriptHistoryTest)
#include "tst_transcripthistory.moc"
