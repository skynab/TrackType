#pragma once

#include <QString>
#include <QList>

// One selectable whisper model in the download catalog.
struct ModelInfo {
    QString name;          // file name / settings key, e.g. "ggml-base.en.bin"
    QString label;         // English label; show displayLabel() (translated)
    QString url;           // download URL
    QString sha256;        // lowercase hex; empty = checksum not verified
    qint64  size = 0;      // expected size in bytes (0 = unknown), for display
    bool    multilingual = false;  // false → English-only (.en); language fixed to "en"
};

// Resolves whisper model files and the download catalog.
//
// Like the UI translations (uitranslator.h), models live under the per-user
// writable QStandardPaths::AppLocalDataLocation, here in a "models/"
// subdirectory so a user can drop a ggml model in by hand.
namespace ModelManager {

// Default model used on first run ("ggml-base.en.bin").
QString defaultModelName();

// Selectable models for the settings UI (default first).
QList<ModelInfo> catalog();

// Catalog entry for `name`, or the default entry if `name` is unknown/empty.
ModelInfo modelInfo(const QString& name);

// `model`'s label in the current UI language (context "ModelManager").
QString displayLabel(const ModelInfo& model);

// <AppLocalDataLocation>/models (ModelProvisioner finds and downloads files there)
QString modelsDir();

} // namespace ModelManager
