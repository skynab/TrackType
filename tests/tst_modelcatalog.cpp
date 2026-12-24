#include <QtTest>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>

#include "modelcatalog.h"
#include "testmodel.h"

// ModelCatalog: the models offered are the catalog's and the whisper models the
// user put in the models folder, told apart from other files by how they start.
class ModelCatalogTest : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void theLargeModelNeedsAFastGpu();
    void downloadsAreOfAFixedRevision();
    void theUsersModelsFollowTheCatalog();
    void theCatalogWinsOverAFile();
    void otherFilesAreNotOffered_data();
    void otherFilesAreNotOffered();
    void onlyFilesInTheFolderAreFound();
    void aModelThatIsGoneIsTheDefault();

private:
    void write(const QString& name, const QByteArray& content)
    {
        QFile f(m_dir->filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(content), content.size());
    }

    std::unique_ptr<QTemporaryDir> m_dir;
};

void ModelCatalogTest::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_dir->isValid());
}

void ModelCatalogTest::theLargeModelNeedsAFastGpu()
{
    const QString large = QStringLiteral("ggml-large-v3-turbo-q5_0.bin");
    const ModelCatalog without(m_dir->path(), ModelCatalog::builtIn(false));
    const ModelCatalog with(m_dir->path(), ModelCatalog::builtIn(true));
    QVERIFY(!without.find(large));
    QVERIFY(with.find(large));
    QVERIFY(!with.find(large)->url.isEmpty());
    QCOMPARE(with.available().first().name, ModelCatalog::defaultModelName());

    // Downloaded, and then the GPU went: still there to choose, as a file.
    write(large, TestModel::multilingual());
    QVERIFY(without.find(large));
}

// A moving one ("main") could stop matching the checksums.
void ModelCatalogTest::downloadsAreOfAFixedRevision()
{
    static const QRegularExpression fixed(QStringLiteral("/resolve/[0-9a-f]{40}/"));
    for (const ModelInfo& m : ModelCatalog::builtIn(true)) {
        QVERIFY2(m.url.contains(fixed), qPrintable(m.url));
        QVERIFY(m.url.endsWith(QLatin1Char('/') + m.name));
        QCOMPARE(m.sha256.size(), 64);
    }
}

void ModelCatalogTest::theUsersModelsFollowTheCatalog()
{
    const ModelCatalog catalog(m_dir->path());
    const qsizetype offered = ModelCatalog::builtIn().size();
    QCOMPARE(catalog.available().size(), offered);   // an empty folder

    write(QStringLiteral("my English.bin"), TestModel::english());
    write(QStringLiteral("medical.en.bin"), TestModel::multilingual());   // the name does not count
    const QList<ModelInfo> models = catalog.available();
    QCOMPARE(models.size(), offered + 2);
    QCOMPARE(models.first().name, ModelCatalog::defaultModelName());

    const ModelInfo& medical = models[offered];
    QCOMPARE(medical.name, QStringLiteral("medical.en.bin"));
    QCOMPARE(ModelCatalog::displayLabel(medical), medical.name);
    QVERIFY(medical.multilingual);
    QVERIFY(medical.url.isEmpty());
    QVERIFY(!models[offered + 1].multilingual);

    QCOMPARE(catalog.modelInfo(medical.name).name, medical.name);
    QVERIFY(catalog.modelInfo(medical.name).multilingual);
}

// A catalog model that was downloaded is listed once, as the catalog has it.
void ModelCatalogTest::theCatalogWinsOverAFile()
{
    const ModelCatalog catalog(m_dir->path());
    write(ModelCatalog::defaultModelName(), TestModel::multilingual());
    QCOMPARE(catalog.available().size(), ModelCatalog::builtIn().size());
    const ModelInfo model = catalog.modelInfo(ModelCatalog::defaultModelName());
    QVERIFY(!model.multilingual);
    QVERIFY(!model.url.isEmpty());
}

void ModelCatalogTest::otherFilesAreNotOffered_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QByteArray>("content");
    QTest::newRow("empty")          << "a.bin" << QByteArray();
    QTest::newRow("cut short")      << "a.bin" << TestModel::english().left(7);
    QTest::newRow("not ggml")       << "a.bin" << QByteArray("GGUF\x03\0\0\0rest", 12);
    QTest::newRow("other ggml")     << "a.bin" << TestModel::withVocabulary(8);
    QTest::newRow("not .bin")       << "a.txt" << TestModel::english();
    QTest::newRow("being downloaded") << "a.bin.part" << TestModel::english();
}

void ModelCatalogTest::otherFilesAreNotOffered()
{
    const ModelCatalog catalog(m_dir->path());
    QFETCH(QString, name);
    QFETCH(QByteArray, content);
    write(name, content);
    QCOMPARE(catalog.available().size(), ModelCatalog::builtIn().size());
    QCOMPARE(catalog.modelInfo(name).name, ModelCatalog::defaultModelName());
}

// The name comes from the settings file, which can say anything.
void ModelCatalogTest::onlyFilesInTheFolderAreFound()
{
    write(QStringLiteral("outside.bin"), TestModel::english());
    QVERIFY(QDir(m_dir->path()).mkpath(QStringLiteral("models/folder.bin")));
    const ModelCatalog catalog(m_dir->filePath(QStringLiteral("models")));

    for (const QString& name : {QStringLiteral("../outside.bin"), QStringLiteral("folder.bin"),
                                m_dir->filePath(QStringLiteral("outside.bin")), QString()})
        QCOMPARE(catalog.modelInfo(name).name, ModelCatalog::defaultModelName());
    QCOMPARE(catalog.available().size(), ModelCatalog::builtIn().size());
}

void ModelCatalogTest::aModelThatIsGoneIsTheDefault()
{
    const ModelCatalog catalog(m_dir->path());
    const QString name = QStringLiteral("mine.bin");
    write(name, TestModel::english());
    QCOMPARE(catalog.modelInfo(name).name, name);
    QVERIFY(QFile::remove(m_dir->filePath(name)));
    QVERIFY(!catalog.find(name));
    QCOMPARE(catalog.modelInfo(name).name, ModelCatalog::defaultModelName());
}

QTEST_GUILESS_MAIN(ModelCatalogTest)
#include "tst_modelcatalog.moc"
