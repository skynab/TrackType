#include "modelcatalog.h"

#include <QCoreApplication>
#include <QStandardPaths>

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
    const QList<ModelInfo> models = all();
    for (const ModelInfo& m : models) {
        if (m.name == name)
            return m;
    }
    return models.first();   // default
}

QString ModelCatalog::modelsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
         + "/models";
}

QString ModelCatalog::displayLabel(const ModelInfo& model)
{
    return QCoreApplication::translate("ModelCatalog", model.label.toUtf8().constData());
}
