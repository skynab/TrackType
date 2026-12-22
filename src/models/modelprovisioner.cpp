#include "modelprovisioner.h"

#include "logging.h"
#include "modeldownloader.h"

#include <QDir>
#include <QFileInfo>
#include <utility>

ModelProvisioner::ModelProvisioner(const QString& modelsDir, Catalog catalog,
                                   QObject* parent)
    : QObject(parent)
    , m_modelsDir(modelsDir)
    , m_catalog(std::move(catalog))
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
        if (model.size > 0 && file.size() != model.size) {
            qCWarning(lcModels, "%s is %lld bytes, the catalog says %lld: not loading it",
                      qUtf8Printable(path), qlonglong(file.size()), qlonglong(model.size));
            emit failed(tr("The model file %1 is incomplete or damaged "
                           "(%2 bytes; %3 expected).")
                            .arg(QDir::toNativeSeparators(path))
                            .arg(file.size()).arg(model.size));
            return;
        }
        qCDebug(lcModels, "using %s", qUtf8Printable(path));
        emit ready(path);
        return;
    }

    startDownload(model);
}

void ModelProvisioner::download(const ModelInfo& model)
{
    if (m_downloader) {
        if (m_downloading.name == model.name)
            return;   // already on its way
        dropDownload();
    }
    startDownload(model);
}

void ModelProvisioner::startDownload(const ModelInfo& model)
{
    const QString path = modelPath(model.name);
    if (model.url.isEmpty()) {
        qCWarning(lcModels, "%s has no download: not fetching it", qUtf8Printable(path));
        emit failed(tr("The model file %1 is missing, and TrackType has no download for it.")
                        .arg(QDir::toNativeSeparators(path)));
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
        if (ok) {
            qCInfo(lcModels, "downloaded %s", qUtf8Printable(path));
            emit ready(path);
        } else {
            qCWarning(lcModels, "download of %s failed: %s",
                      qUtf8Printable(path), qUtf8Printable(error));
            emit failed(error);
        }
    });

    qCInfo(lcModels, "downloading %s from %s", qUtf8Printable(model.name),
           qUtf8Printable(model.url));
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
