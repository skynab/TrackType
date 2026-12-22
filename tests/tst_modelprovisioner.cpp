#include <QtTest>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

#include "modelprovisioner.h"

// ModelProvisioner: finds a model on disk or downloads and verifies it, and
// answers only the latest request.  Downloads come from file:// URLs (Qt
// Network reads them like any other), so no network is needed.
class ModelProvisionerTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void presentModelIsReadyAtOnce();
    void wrongSizedFileIsReportedAndKept();
    void downloadReplacesThePresentFile();
    void modelWithoutADownloadIsNotFetched();
    void namesAreLookedUpInTheCatalog();
    void missingModelIsDownloaded();
    void checksumMismatchFails();
    void cancelReportsFailure();
    void switchingModelDropsRunningDownload();
    void switchingToPresentModelDropsRunningDownload();
    void sameModelAgainKeepsDownload();
    void newRequestFromFailureHandlerWorks();

private:
    // A "remote" model file with `content`, and its catalog entry.
    ModelInfo source(const QString& name, const QByteArray& content,
                     bool goodChecksum = true);
    QString modelsDir() const { return m_tmp->filePath(QStringLiteral("models")); }
    QStringList modelFiles() const { return QDir(modelsDir()).entryList(QDir::Files); }

    QTemporaryDir*    m_tmp    = nullptr;
    ModelProvisioner* m_prov   = nullptr;
    QSignalSpy*       m_ready  = nullptr;
    QSignalSpy*       m_failed = nullptr;
    QSignalSpy*       m_starts = nullptr;
};

void ModelProvisionerTest::init()
{
    m_tmp = new QTemporaryDir;
    QVERIFY(m_tmp->isValid());
    QDir(m_tmp->path()).mkpath(QStringLiteral("remote"));
    m_prov   = new ModelProvisioner(modelsDir());
    m_ready  = new QSignalSpy(m_prov, &ModelProvisioner::ready);
    m_failed = new QSignalSpy(m_prov, &ModelProvisioner::failed);
    m_starts = new QSignalSpy(m_prov, &ModelProvisioner::downloadStarted);
}

void ModelProvisionerTest::cleanup()
{
    delete m_starts;
    delete m_failed;
    delete m_ready;
    delete m_prov;
    delete m_tmp;
}

ModelInfo ModelProvisionerTest::source(const QString& name, const QByteArray& content,
                                       bool goodChecksum)
{
    const QString path = m_tmp->filePath(QStringLiteral("remote/") + name);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(content) != content.size())
        qFatal("cannot write test source %s", qPrintable(path));
    f.close();

    const QByteArray hashed = goodChecksum ? content : content + "tampered";
    ModelInfo m;
    m.name   = name;
    m.label  = name;
    m.url    = QUrl::fromLocalFile(path).toString();
    m.sha256 = QString::fromLatin1(
        QCryptographicHash::hash(hashed, QCryptographicHash::Sha256).toHex());
    m.size   = content.size();
    return m;
}

void ModelProvisionerTest::presentModelIsReadyAtOnce()
{
    QDir().mkpath(modelsDir());
    QFile f(m_prov->modelPath(QStringLiteral("a.bin")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("model");
    f.close();

    ModelInfo m;
    m.name = QStringLiteral("a.bin");   // no URL: must not be downloaded
    m_prov->provision(m);

    QCOMPARE(m_ready->count(), 1);      // before provision() returned
    QCOMPARE(m_ready->at(0).at(0).toString(), m_prov->modelPath(QStringLiteral("a.bin")));
    QCOMPARE(m_starts->count(), 0);
    QVERIFY(!m_prov->isDownloading());
}

// A file of another size than the catalog's (a truncated copy, say) is not
// loaded; nor is it deleted or replaced unasked, since the user may have put
// it there.
void ModelProvisionerTest::wrongSizedFileIsReportedAndKept()
{
    QDir().mkpath(modelsDir());
    QFile f(m_prov->modelPath(QStringLiteral("a.bin")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("mod");
    f.close();

    m_prov->provision(source(QStringLiteral("a.bin"), "model a"));
    QCOMPARE(m_failed->count(), 1);    // before provision() returned
    QVERIFY(m_failed->at(0).at(0).toString().contains(QStringLiteral("a.bin")));
    QCOMPARE(m_ready->count(), 0);
    QCOMPARE(m_starts->count(), 0);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), QByteArray("mod"));
}

void ModelProvisionerTest::downloadReplacesThePresentFile()
{
    QDir().mkpath(modelsDir());
    QFile f(m_prov->modelPath(QStringLiteral("a.bin")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("model x");                // the right size, but it would not load
    f.close();

    const ModelInfo a = source(QStringLiteral("a.bin"), "model a");
    m_prov->download(a);
    m_prov->download(a);               // asked twice: one download
    QCOMPARE(m_starts->count(), 1);
    QTRY_COMPARE(m_ready->count(), 1);
    QCOMPARE(m_failed->count(), 0);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), QByteArray("model a"));
    QCOMPARE(modelFiles(), QStringList{QStringLiteral("a.bin")});
}

// A model the user added, gone or not loading: there is nothing to fetch.
void ModelProvisionerTest::modelWithoutADownloadIsNotFetched()
{
    QDir().mkpath(modelsDir());
    ModelInfo mine;
    mine.name = QStringLiteral("mine.bin");
    ModelProvisioner prov(modelsDir(), [&](const QString& name){
        return name == mine.name ? mine : source(name, "model");
    });
    QVERIFY(!prov.canDownload(mine.name));
    QVERIFY(prov.canDownload(QStringLiteral("a.bin")));

    QSignalSpy failed(&prov, &ModelProvisioner::failed);
    QSignalSpy started(&prov, &ModelProvisioner::downloadStarted);
    prov.provision(mine.name);
    prov.download(mine.name);
    QCOMPARE(failed.count(), 2);
    QVERIFY(failed.at(0).at(0).toString().contains(mine.name));
    QCOMPARE(started.count(), 0);
    QVERIFY(!prov.isDownloading());
}

void ModelProvisionerTest::namesAreLookedUpInTheCatalog()
{
    const ModelInfo a = source(QStringLiteral("a.bin"), "model a");
    QStringList asked;
    ModelProvisioner prov(modelsDir(), [&](const QString& name){
        asked << name;
        return a;
    });
    QSignalSpy ready(&prov, &ModelProvisioner::ready);

    prov.provision(QStringLiteral("a.bin"));
    QTRY_COMPARE(ready.count(), 1);
    QCOMPARE(asked, QStringList{QStringLiteral("a.bin")});
    QCOMPARE(ready.at(0).at(0).toString(), prov.modelPath(QStringLiteral("a.bin")));
}

void ModelProvisionerTest::missingModelIsDownloaded()
{
    const QByteArray content(64 * 1024, 'x');
    m_prov->provision(source(QStringLiteral("a.bin"), content));
    QCOMPARE(m_starts->count(), 1);
    QCOMPARE(m_starts->at(0).at(0).toString(), QStringLiteral("a.bin"));
    QVERIFY(m_prov->isDownloading());

    QTRY_COMPARE(m_ready->count(), 1);
    QCOMPARE(m_failed->count(), 0);
    QVERIFY(!m_prov->isDownloading());

    QFile f(m_prov->modelPath(QStringLiteral("a.bin")));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QCOMPARE(f.readAll(), content);
    QCOMPARE(modelFiles(), QStringList{QStringLiteral("a.bin")});   // no .part left
}

void ModelProvisionerTest::checksumMismatchFails()
{
    m_prov->provision(source(QStringLiteral("a.bin"), "model", /*goodChecksum*/ false));
    QTRY_COMPARE(m_failed->count(), 1);
    QCOMPARE(m_ready->count(), 0);
    QVERIFY(modelFiles().isEmpty());   // neither the model nor a .part
}

void ModelProvisionerTest::cancelReportsFailure()
{
    m_prov->provision(source(QStringLiteral("a.bin"), "model"));
    m_prov->cancel();

    QCOMPARE(m_failed->count(), 1);    // synchronous
    QVERIFY(!m_prov->isDownloading());
    QTest::qWait(50);                  // and nothing arrives later
    QCOMPARE(m_ready->count(), 0);
    QCOMPARE(m_failed->count(), 1);
    QVERIFY(modelFiles().isEmpty());

    m_prov->cancel();                  // idle: no-op
    QCOMPARE(m_failed->count(), 1);
}

void ModelProvisionerTest::switchingModelDropsRunningDownload()
{
    // E.g. the user picks another model in Settings mid-download.
    m_prov->provision(source(QStringLiteral("a.bin"), "model a"));
    m_prov->provision(source(QStringLiteral("b.bin"), "model b"));
    QCOMPARE(m_starts->count(), 2);

    QTRY_COMPARE(m_ready->count(), 1);
    QCOMPARE(m_ready->at(0).at(0).toString(), m_prov->modelPath(QStringLiteral("b.bin")));
    QTest::qWait(50);
    QCOMPARE(m_ready->count(), 1);     // nothing for a.bin, not even a failure
    QCOMPARE(m_failed->count(), 0);
    QCOMPARE(modelFiles(), QStringList{QStringLiteral("b.bin")});
}

void ModelProvisionerTest::switchingToPresentModelDropsRunningDownload()
{
    QDir().mkpath(modelsDir());
    QFile f(m_prov->modelPath(QStringLiteral("b.bin")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("model b");
    f.close();

    m_prov->provision(source(QStringLiteral("a.bin"), "model a"));
    ModelInfo b;
    b.name = QStringLiteral("b.bin");
    m_prov->provision(b);
    QCOMPARE(m_ready->count(), 1);
    QVERIFY(!m_prov->isDownloading());

    QTest::qWait(50);
    QCOMPARE(m_ready->count(), 1);
    QCOMPARE(m_failed->count(), 0);
    QCOMPARE(modelFiles(), QStringList{QStringLiteral("b.bin")});
}

void ModelProvisionerTest::sameModelAgainKeepsDownload()
{
    const ModelInfo a = source(QStringLiteral("a.bin"), "model a");
    m_prov->provision(a);
    m_prov->provision(a);   // e.g. Settings closed with OK, model unchanged
    QCOMPARE(m_starts->count(), 1);
    QTRY_COMPARE(m_ready->count(), 1);
    QTest::qWait(50);
    QCOMPARE(m_ready->count(), 1);
}

void ModelProvisionerTest::newRequestFromFailureHandlerWorks()
{
    // A handler may start over (e.g. retry) from inside failed().
    const ModelInfo good = source(QStringLiteral("b.bin"), "model b");
    connect(m_prov, &ModelProvisioner::failed, this, [&]{
        if (m_failed->count() == 1)   // the spy saw it first
            m_prov->provision(good);
    });
    m_prov->provision(source(QStringLiteral("a.bin"), "model a", /*goodChecksum*/ false));
    QTRY_COMPARE(m_ready->count(), 1);
    QCOMPARE(m_failed->count(), 1);
    QCOMPARE(modelFiles(), QStringList{QStringLiteral("b.bin")});
}

QTEST_GUILESS_MAIN(ModelProvisionerTest)
#include "tst_modelprovisioner.moc"
