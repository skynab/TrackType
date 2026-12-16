#pragma once

#include <QObject>
#include <QString>

#include "modelmanager.h"

class ModelDownloader;

// ─────────────────────────────────────────────────────────────────────────────
//  ModelProvisioner — makes a speech model file available: reports it at once
//  if it is already in the models folder, otherwise downloads (and verifies)
//  it first.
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
    // `modelsDir` is where model files live (ModelManager::modelsDir() in the
    // app); it is created when a download needs it.
    explicit ModelProvisioner(const QString& modelsDir, QObject* parent = nullptr);
    ~ModelProvisioner() override;

    // Make `model` available: ready() before returning if the file is there,
    // otherwise downloadStarted(), progress() and then ready() or failed().
    void provision(const ModelInfo& model);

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
    void dropDownload();   // abandon the running download, silently

    QString          m_modelsDir;
    ModelDownloader* m_downloader = nullptr;   // the running download, if any
    ModelInfo        m_downloading;            // what it is fetching
};
