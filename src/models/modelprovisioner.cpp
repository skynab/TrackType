#include "modelprovisioner.h"

#include "modeldownloader.h"

#include <QFileInfo>

ModelProvisioner::ModelProvisioner(const QString& modelsDir, QObject* parent)
    : QObject(parent)
    , m_modelsDir(modelsDir)
{
}

ModelProvisioner::~ModelProvisioner()
{
    dropDownload();
}

QString ModelProvisioner::modelPath(const QString& name) const
{
    return m_modelsDir + QLatin1Char('/') + name;
}

void ModelProvisioner::provision(const ModelInfo& model)
{
    if (m_downloader) {
        if (m_downloading.name == model.name)
            return;   // already on its way
        dropDownload();   // superseded: only the latest request is answered
    }

    const QString path = modelPath(model.name);
    const QFileInfo file(path);
    if (file.exists() && file.size() > 0) {
        emit ready(path);
        return;
    }

    m_downloading = model;
    m_downloader  = new ModelDownloader(this);
    connect(m_downloader, &ModelDownloader::progress, this, &ModelProvisioner::progress);
    connect(m_downloader, &ModelDownloader::finished, this,
            [this, path](bool ok, const QString& error){
        // Done with it before reporting, so a handler may provision() again.
        m_downloader->deleteLater();
        m_downloader = nullptr;
        if (ok)
            emit ready(path);
        else
            emit failed(error);
    });

    emit downloadStarted(model.name);
    m_downloader->start(model.url, path, model.sha256);   // creates modelsDir
}

void ModelProvisioner::cancel()
{
    if (m_downloader)
        m_downloader->cancel();   // reported through finished(false, …)
}

void ModelProvisioner::dropDownload()
{
    if (!m_downloader)
        return;
    ModelDownloader* old = m_downloader;
    m_downloader = nullptr;
    old->disconnect(this);
    old->cancel();        // synchronous: its partial file is already gone
    old->deleteLater();   // we may be inside one of its signals
}
