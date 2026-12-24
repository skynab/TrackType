#include "modelcatalog.h"

#include "logging.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QtEndian>

#include <optional>

namespace {
const char* kDefaultModel = "ggml-base.en.bin";
// A fixed revision, not "main": a file changed there would no longer match its
// checksum here, and nobody could download it.  CI takes its test model from the
// same one (build.yml).
const char* kBaseUrl = "https://huggingface.co/ggerganov/whisper.cpp/resolve/"
    "5359861c739e955e79d9a303bcbc70fb988958b1/";

// Download catalog.  Labels are marked for translation here and translated
// when shown (displayLabel), so they follow a language change.  Checksums and
// sizes are the Hugging Face LFS values for ggerganov/whisper.cpp, so every
// download is verified.  Order matters: the default model is listed first.
QList<ModelInfo> makeCatalog(bool fastGpu)
{
    QList<ModelInfo> models{
        { "ggml-base.en.bin", QT_TRANSLATE_NOOP("ModelCatalog", "Base — English (default)"),
          QString(kBaseUrl) + "ggml-base.en.bin",
          "a03779c86df3323075f5e796cb2ce5029f00ec8869eee3fdfb897afe36c6d002",
          147964211, false },
        // ~3 points lower word error rate than base.en in the dictation eval, but
        // each final decode takes ~3x longer: on a 4-core CPU the last text
        // arrived ~4-5 s after stopping (base.en: ~1.3 s).
        { "ggml-small.en.bin", QT_TRANSLATE_NOOP("ModelCatalog", "Small — English (more accurate, slower)"),
          QString(kBaseUrl) + "ggml-small.en.bin",
          "c6138d6d58ecc8322097e0f987c32f1be8bb0a18532a3f88f734d1bbf9c41e5d",
          487614201, false },
        { "ggml-tiny.en.bin", QT_TRANSLATE_NOOP("ModelCatalog", "Tiny — English (fastest)"),
          QString(kBaseUrl) + "ggml-tiny.en.bin",
          "921e4cf8686fdd993dcd081a5da5b6c365bfde1162e72b08d75ac75289920b1f",
          77704715, false },
        { "ggml-base.bin",    QT_TRANSLATE_NOOP("ModelCatalog", "Base — multilingual"),
          QString(kBaseUrl) + "ggml-base.bin",
          "60ed5bc3dd14eea856493d334349b405782ddcaf0028d4b5df4088345fba2efe",
          147951465, true },
        { "ggml-small.bin",   QT_TRANSLATE_NOOP("ModelCatalog", "Small — multilingual (more accurate, slower)"),
          QString(kBaseUrl) + "ggml-small.bin",
          "1be3a9b2063867b937e64e2ec7483364a79917e157fa98c5d94b5c1fffea987b",
          487601967, true },
    };
    if (fastGpu) {
        // On an M1 Pro the last text arrived ~1 s after stopping (base.en:
        // ~0.15 s), with half of base.en's word errors on a few synthetic
        // clips; on its CPU, ~3 s, and slower than real time.
        models.append({ "ggml-large-v3-turbo-q5_0.bin", QT_TRANSLATE_NOOP("ModelCatalog", "Large — multilingual (most accurate, slowest)"),
          QString(kBaseUrl) + "ggml-large-v3-turbo-q5_0.bin",
          "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2",
          574041195, true });
    }
    return models;
}

// Whether the whisper model at `path` is multilingual, or nothing if it is not
// a whisper model.  Read from how the file starts, as whisper.cpp does: the
// ggml magic number, then the vocabulary's size, which is 51864 for an
// English-only model and larger for the others.  (Other ggml files have
// something else there: the voice-activity models, a short string's length.)
std::optional<bool> readMultilingual(const QString& path)
{
    constexpr quint32 kMagic        = 0x67676d6c;   // "ggml"
    constexpr qint32  kEnglishVocab = 51864;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QByteArray head = file.read(8);
    if (head.size() < 8 || qFromLittleEndian<quint32>(head.constData()) != kMagic)
        return std::nullopt;
    const auto vocab = qFromLittleEndian<qint32>(head.constData() + 4);
    if (vocab < kEnglishVocab)
        return std::nullopt;
    return vocab > kEnglishVocab;
}
} // namespace

ModelCatalog::ModelCatalog(const QString& modelsDir, const QList<ModelInfo>& offered)
    : m_modelsDir(modelsDir)
    , m_offered(offered)
{
    Q_ASSERT(!m_offered.isEmpty());
}

QList<ModelInfo> ModelCatalog::builtIn(bool fastGpu)
{
    return makeCatalog(fastGpu);
}

QString ModelCatalog::defaultModelName()
{
    return QString::fromLatin1(kDefaultModel);
}

QString ModelCatalog::defaultModelsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
         + "/models";
}

std::optional<ModelInfo> ModelCatalog::offeredModel(const QString& name) const
{
    for (const ModelInfo& m : m_offered) {
        if (m.name == name)
            return m;
    }
    return std::nullopt;
}

// The model the user added as `name` in the models folder, if there is one.
std::optional<ModelInfo> ModelCatalog::addedModel(const QString& name) const
{
    // The name comes from the settings file: a file in the folder, no path.
    if (!name.endsWith(QLatin1String(".bin"), Qt::CaseInsensitive)
        || QFileInfo(name).fileName() != name)
        return std::nullopt;
    const std::optional<bool> multilingual =
        readMultilingual(m_modelsDir + QLatin1Char('/') + name);
    if (!multilingual)
        return std::nullopt;
    ModelInfo m;
    m.name         = name;
    m.label        = name;
    m.multilingual = *multilingual;
    return m;
}

std::optional<ModelInfo> ModelCatalog::find(const QString& name) const
{
    if (const auto model = offeredModel(name))
        return model;
    return addedModel(name);
}

ModelInfo ModelCatalog::modelInfo(const QString& name) const
{
    return find(name).value_or(m_offered.first());
}

QList<ModelInfo> ModelCatalog::available() const
{
    QList<ModelInfo> models = m_offered;
    const QStringList files = QDir(m_modelsDir).entryList(
        {QStringLiteral("*.bin")}, QDir::Files, QDir::Name | QDir::IgnoreCase);
    for (const QString& name : files) {
        if (offeredModel(name))
            continue;
        if (const auto model = addedModel(name))
            models << *model;
        else
            qCInfo(lcModels, "%s is not a whisper model in ggml format: not offering it",
                   qUtf8Printable(name));
    }
    return models;
}

QString ModelCatalog::displayLabel(const ModelInfo& model)
{
    if (model.url.isEmpty())
        return model.label;   // the user's own file: its name
    return QCoreApplication::translate("ModelCatalog", model.label.toUtf8().constData());
}
