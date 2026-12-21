#include <QtTest>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrl>

#include "modeldownloader.h"

// ModelDownloader on its own: what happens to the file already at the
// destination, and a server that stops sending.  ModelProvisioner's tests
// cover the downloads it starts (from file:// URLs).
class ModelDownloaderTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void verifiedDownloadReplacesTheFile();
    void failedDownloadKeepsTheFile();
    void stalledDownloadFails();

private:
    QString path(const QString& name) const { return m_tmp->filePath(name); }
    void write(const QString& name, const QByteArray& content) const;
    QByteArray read(const QString& name) const;
    static QString sha256(const QByteArray& content);

    QTemporaryDir* m_tmp = nullptr;
};

void ModelDownloaderTest::init()
{
    m_tmp = new QTemporaryDir;
    QVERIFY(m_tmp->isValid());
}

void ModelDownloaderTest::cleanup()
{
    delete m_tmp;
}

void ModelDownloaderTest::write(const QString& name, const QByteArray& content) const
{
    QFile f(path(name));
    if (!f.open(QIODevice::WriteOnly) || f.write(content) != content.size())
        qFatal("cannot write %s", qPrintable(path(name)));
}

QByteArray ModelDownloaderTest::read(const QString& name) const
{
    QFile f(path(name));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QString ModelDownloaderTest::sha256(const QByteArray& content)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
}

void ModelDownloaderTest::verifiedDownloadReplacesTheFile()
{
    write(QStringLiteral("remote.bin"), "new model");
    write(QStringLiteral("model.bin"), "old model");

    ModelDownloader dl;
    QSignalSpy finished(&dl, &ModelDownloader::finished);
    dl.start(QUrl::fromLocalFile(path(QStringLiteral("remote.bin"))).toString(),
             path(QStringLiteral("model.bin")), sha256("new model"));
    QTRY_COMPARE(finished.count(), 1);
    QVERIFY2(finished.at(0).at(0).toBool(), qPrintable(finished.at(0).at(1).toString()));
    QCOMPARE(read(QStringLiteral("model.bin")), QByteArray("new model"));
    QVERIFY(!QFile::exists(path(QStringLiteral("model.bin.part"))));
}

// A download that does not verify never touches the file it would replace.
void ModelDownloaderTest::failedDownloadKeepsTheFile()
{
    write(QStringLiteral("remote.bin"), "new model");
    write(QStringLiteral("model.bin"), "old model");

    ModelDownloader dl;
    QSignalSpy finished(&dl, &ModelDownloader::finished);
    dl.start(QUrl::fromLocalFile(path(QStringLiteral("remote.bin"))).toString(),
             path(QStringLiteral("model.bin")), sha256("something else"));
    QTRY_COMPARE(finished.count(), 1);
    QVERIFY(!finished.at(0).at(0).toBool());
    QCOMPARE(read(QStringLiteral("model.bin")), QByteArray("old model"));
    QVERIFY(!QFile::exists(path(QStringLiteral("model.bin.part"))));
}

// A server that answers, sends a little and then nothing more: the download
// fails once the stall timeout passes, rather than waiting forever.
void ModelDownloaderTest::stalledDownloadFails()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QPointer<QTcpSocket> client;
    connect(&server, &QTcpServer::newConnection, this, [&]{
        client = server.nextPendingConnection();
        connect(client, &QTcpSocket::readyRead, client, [&]{
            client->readAll();   // the request; answer it, then go quiet
            client->write("HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\nabc");
        });
    });

    ModelDownloader dl;
    dl.setStallTimeout(300);
    QSignalSpy finished(&dl, &ModelDownloader::finished);
    dl.start(QStringLiteral("http://127.0.0.1:%1/model.bin").arg(server.serverPort()),
             path(QStringLiteral("model.bin")));
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
    QVERIFY(!finished.at(0).at(0).toBool());
    QVERIFY2(finished.at(0).at(1).toString().contains(QStringLiteral("stalled")),
             qPrintable(finished.at(0).at(1).toString()));
    QVERIFY(QDir(m_tmp->path()).entryList(QDir::Files).isEmpty());   // no .part left
}

QTEST_GUILESS_MAIN(ModelDownloaderTest)
#include "tst_modeldownloader.moc"
