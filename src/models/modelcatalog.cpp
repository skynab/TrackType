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
const char* kBaseUrl = "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/";

// Download catalog.  Labels are marked for translation here and translated
// when shown (displayLabel), so they follow a language change.  Checksums and sizes are the Hugging Face LFS values for
// ggerganov/whisper.cpp, so every download is verified.  Order matters: the
// default model is listed first.
QList<ModelInfo> makeCatalog()
{
    return {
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
    };
}

QString& modelsDirOverride()
{
    static QString dir;
    return dir;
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

// The model the user added as `name` in the models folder, if there is one.
std::optional<ModelInfo> addedModel(const QString& name)
{
    // The name comes from the settings file: a file in the folder, no path.
    if (!name.endsWith(QLatin1String(".bin"), Qt::CaseInsensitive)
        || QFileInfo(name).fileName() != name)
        return std::nullopt;
    const std::optional<bool> multilingual =
        readMultilingual(ModelCatalog::modelsDir() + QLatin1Char('/') + name);
    if (!multilingual)
        return std::nullopt;
    ModelInfo m;
    m.name         = name;
    m.label        = name;
    m.multilingual = *multilingual;
    return m;
}

// The catalog's entry for `name`, if it has one.
std::optional<ModelInfo> catalogModel(const QString& name)
{
    for (const ModelInfo& m : ModelCatalog::all()) {
        if (m.name == name)
            return m;
    }
    return std::nullopt;
}
} // namespace

QString ModelCatalog::defaultModelName()
{
    return QString::fromLatin1(kDefaultModel);
}

QList<ModelInfo> ModelCatalog::all()
{
    static const QList<ModelInfo> models = makeCatalog();   // built once
    return models;
}

ModelInfo ModelCatalog::modelInfo(const QString& name)
{
    if (const auto model = catalogModel(name))
        return *model;
    if (const auto model = addedModel(name))
        return *model;
    return all().first();   // default
}

QList<ModelInfo> ModelCatalog::available()
{
    QList<ModelInfo> models = all();
    const QStringList files = QDir(modelsDir()).entryList(
        {QStringLiteral("*.bin")}, QDir::Files, QDir::Name | QDir::IgnoreCase);
    for (const QString& name : files) {
        if (catalogModel(name))
            continue;
        if (const auto model = addedModel(name))
            models << *model;
        else
            qCInfo(lcModels, "%s is not a whisper model in ggml format: not offering it",
                   qUtf8Printable(name));
    }
    return models;
}

QString ModelCatalog::modelsDir()
{
    if (!modelsDirOverride().isEmpty())
        return modelsDirOverride();
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
         + "/models";
}

void ModelCatalog::setModelsDir(const QString& dir)
{
    modelsDirOverride() = dir;
}

QString ModelCatalog::displayLabel(const ModelInfo& model)
{
    if (model.url.isEmpty())
        return model.label;   // the user's own file: its name
    return QCoreApplication::translate("ModelCatalog", model.label.toUtf8().constData());
}
