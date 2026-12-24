#pragma once

#include <QList>
#include <QString>

#include <optional>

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
// A user can drop a whisper model in ggml format in that folder by hand (a .bin
// file of any name): it is offered under its file name, and used as it is,
// since there is nothing to check it against.
//
// A plain value: Application makes the app's, tests make one over a folder and
// models of their own.
class ModelCatalog
{
public:
    // `modelsDir` is the folder model files live in (defaultModelsDir() in the
    // app); it need not exist.  `offered` are the models to download, default
    // first; there must be one.
    explicit ModelCatalog(const QString& modelsDir,
                          const QList<ModelInfo>& offered = builtIn(false));

    // The models TrackType offers for download (default first).  The Large one
    // only with `fastGpu` (WhisperDecoder::hasFastGpu()): a CPU is too slow.
    static QList<ModelInfo> builtIn(bool fastGpu = false);
    // Default model used on first run ("ggml-base.en.bin").
    static QString defaultModelName();
    // Like the UI translations (uilanguage.h), models live under the per-user
    // writable folder: <AppLocalDataLocation>/models.
    static QString defaultModelsDir();

    QString modelsDir() const { return m_modelsDir; }

    // Selectable models for the settings UI: the ones offered for download,
    // then the models the user added, by name.  Looks in the folder each time,
    // so a new file shows up.
    QList<ModelInfo> available() const;

    // The entry for `name`: a model offered for download, or a file the user
    // added.  Nothing if it is neither (any more).
    std::optional<ModelInfo> find(const QString& name) const;

    // The model to use when `name` was chosen: find(), else the default.
    ModelInfo modelInfo(const QString& name) const;

    // `model`'s label in the current UI language (context "ModelCatalog").
    static QString displayLabel(const ModelInfo& model);

private:
    std::optional<ModelInfo> offeredModel(const QString& name) const;
    std::optional<ModelInfo> addedModel(const QString& name) const;

    QString          m_modelsDir;
    QList<ModelInfo> m_offered;
};
