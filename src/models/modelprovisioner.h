#pragma once

#include <QObject>
#include <QString>
#include <functional>

#include "modelcatalog.h"

class ModelDownloader;

// ─────────────────────────────────────────────────────────────────────────────
//  ModelProvisioner — makes a speech model file available: reports it at once
//  if it is already in the models folder, otherwise downloads (and verifies)
//  it first.
//
//  A file on disk counts only if it has the catalog's size (when the catalog
//  gives one): a truncated copy can load and decode garbage.  One that does
//  not is reported as failed() and left alone, since the user may have put it
//  there; download() replaces it, once a new copy is verified.  A model the
//  user added has no size to check and nowhere to be downloaded from: it is
//  used as it is, or failed() if it is gone.
//
//  One request at a time.  Asking for another model while a download is
//  running cancels that download and discards its partial file without a
//  report: only the latest request is answered.  Asking again for the model
//  being downloaded lets the download continue.
//
//  No GUI: MainWindow shows the progress dialog and the outcome.
// ─────────────────────────────────────────────────────────────────────────────
class ModelProvisioner : public QObject
{
    Q_OBJECT
public:
    // The catalog entry for a model name (URL, checksum, size).
    using Catalog = std::function<ModelInfo(const QString& name)>;

    // `modelsDir` is where model files live (ModelCatalog::modelsDir() in the
    // app); it is created when a download needs it.  `catalog` describes the
    // models asked for by name; tests pass stand-ins.
    explicit ModelProvisioner(const QString& modelsDir,
                              Catalog catalog = &ModelCatalog::modelInfo,
                              QObject* parent = nullptr);
    ~ModelProvisioner() override;

    // Make `model` available: ready() before returning if the file is there,
    // failed() before returning if it is there but not the expected size,
    // otherwise downloadStarted(), progress() and then ready() or failed().
    void provision(const ModelInfo& model);

    // Download `model` even if its file is there (a damaged copy, or one the
    // recognizer could not load); the file is replaced only by a verified
    // download.  downloadStarted(), progress(), then ready() or failed().
    void download(const ModelInfo& model);

    // The same for the catalog's entry for `name`.
    void provision(const QString& name) { provision(m_catalog(name)); }
    void download(const QString& name)  { download(m_catalog(name)); }

    // Whether there is anywhere to download `name` from (not a model the user
    // added).
    bool canDownload(const QString& name) const { return !m_catalog(name).url.isEmpty(); }

    // Stop the running download; failed() reports it.  No-op when idle.
    void cancel();

    bool    isDownloading() const { return m_downloader != nullptr; }
    QString modelPath(const QString& name) const;

signals:
    // `name` is the model file being downloaded.
    void downloadStarted(const QString& name);
    // `total` is -1 when the server does not say how large the file is.
    void progress(qint64 received, qint64 total);
    // The model file is in place at `path`.
    void ready(const QString& path);
    // The download failed or was canceled; `error` is human-readable.
    void failed(const QString& error);

private:
    void startDownload(const ModelInfo& model);
    void dropDownload();   // abandon the running download, silently

    QString          m_modelsDir;
    Catalog          m_catalog;
    ModelDownloader* m_downloader = nullptr;   // the running download, if any
    ModelInfo        m_downloading;            // what it is fetching
};
