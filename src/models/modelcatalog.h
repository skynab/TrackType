#pragma once

#include <QString>
#include <QList>

// One selectable whisper model: from the download catalog, or a file the user
// added, which has no URL, checksum or expected size.
struct ModelInfo {
    QString name;          // file name / settings key, e.g. "ggml-base.en.bin"
    QString label;         // English label; show displayLabel() (translated)
    QString url;           // download URL; empty = the user's own file
    QString sha256;        // lowercase hex; empty = checksum not verified
    qint64  size = 0;      // expected size in bytes (0 = unknown), for display
    bool    multilingual = false;  // false → English-only (.en); language fixed to "en"
};

// The whisper models TrackType offers: what each is, where it is downloaded
// from and how it is checked, and the folder model files live in.
// ModelProvisioner finds or downloads the files.
//
// Like the UI translations (uilanguage.h), models live under the per-user
// writable QStandardPaths::AppLocalDataLocation, here in a "models/"
// subdirectory.  A user can drop a whisper model in ggml format there by hand
// (a .bin file of any name): it is offered under its file name, and used as it
// is, since there is nothing to check it against.
namespace ModelCatalog {

// Default model used on first run ("ggml-base.en.bin").
QString defaultModelName();

// The download catalog (default first).
QList<ModelInfo> all();

// Selectable models for the settings UI: the catalog, then the models the user
// added, by name.  Looks in the folder each time, so a new file shows up.
QList<ModelInfo> available();

// The entry for `name`, from the catalog or for a file the user added, or the
// default entry if it is neither (any more).
ModelInfo modelInfo(const QString& name);

// `model`'s label in the current UI language (context "ModelCatalog").
QString displayLabel(const ModelInfo& model);

// <AppLocalDataLocation>/models (ModelProvisioner finds and downloads files there)
QString modelsDir();

// Have modelsDir() be `dir` instead (tests); empty: the folder above again.
void setModelsDir(const QString& dir);

} // namespace ModelCatalog
