#include "modeldownloader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include <filesystem>
#include <system_error>

namespace {
// Move `from` to `to`, replacing `to` if it exists, in one step: `to` is the
// old file or the new one, never missing.  (QFile::rename() will not replace
// a file, so it would need a remove() first, which loses the old file if the
// rename then fails.)  std::filesystem::rename() replaces, on every OS.
bool replaceFile(const QString& from, const QString& to, QString* error)
{
    std::error_code ec;
    std::filesystem::rename(QFileInfo(from).filesystemAbsoluteFilePath(),
                            QFileInfo(to).filesystemAbsoluteFilePath(), ec);
    if (ec && error)
        *error = QString::fromStdString(ec.message());
    return !ec;
}
} // namespace

ModelDownloader::ModelDownloader(QObject* parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
}

ModelDownloader::~ModelDownloader()
{
    cleanup();
}

void ModelDownloader::start(const QString& url, const QString& destPath,
                            const QString& expectedSha256)
{
    if (m_reply) {
        emit finished(false, tr("A download is already in progress."));
        return;
    }

    m_destPath    = destPath;
    m_partPath    = destPath + ".part";
    m_expectedSha = expectedSha256.toLower();
    m_hash.reset();

    // Ensure the target directory exists.
    QDir().mkpath(QFileInfo(destPath).absolutePath());

    // Fresh temp file (discard any stale partial download).
    m_file = new QFile(m_partPath, this);
    if (!m_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString err = m_file->errorString();
        cleanup();
        emit finished(false, tr("Cannot write to %1: %2").arg(m_partPath, err));
        return;
    }

    QNetworkRequest req{QUrl(url)};
    // HuggingFace 'resolve' URLs redirect to a CDN — follow redirects safely.
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, "TrackType");
    // Aborts the reply when no data has moved for this long (not a limit on
    // the whole download, which may take minutes on a slow link).
    req.setTransferTimeout(m_stallTimeoutMs);

    m_reply = m_nam->get(req);
    connect(m_reply, &QNetworkReply::readyRead, this, &ModelDownloader::onReadyRead);
    connect(m_reply, &QNetworkReply::finished,  this, &ModelDownloader::onReplyFinished);
    connect(m_reply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total){ emit progress(received, total); });
}

void ModelDownloader::cancel()
{
    if (!m_reply)
        return;
    // Synchronous, whatever the network backend does with abort(): when this
    // returns, the partial file is gone and finished(false, …) was emitted.
    m_reply->disconnect(this);
    m_reply->abort();
    fail(tr("Download canceled."));
}

void ModelDownloader::onReadyRead()
{
    // A reply the transfer timeout aborted is closed: nothing to read.
    if (!m_reply || !m_file || !m_reply->isOpen())
        return;
    const QByteArray chunk = m_reply->readAll();
    if (chunk.isEmpty())
        return;
    if (m_file->write(chunk) != chunk.size()) {
        // fail() disconnects the reply, so its pending finished() is ignored —
        // this guarantees a single finished(false) emission.
        fail(tr("Write error: %1").arg(m_file->errorString()));
        return;
    }
    m_hash.addData(chunk);
}

void ModelDownloader::onReplyFinished()
{
    if (!m_reply)
        return;

    // Drain anything still buffered before inspecting the result.  A write error
    // during the drain calls fail() and clears m_reply — bail out if so.
    onReadyRead();
    if (!m_reply)
        return;

    switch (m_reply->error()) {
    case QNetworkReply::NoError:
        break;
    // Our own cancel() disconnects first, so a canceled reply that reaches
    // here was aborted by the transfer timeout.
    case QNetworkReply::OperationCanceledError:
    case QNetworkReply::TimeoutError:
        fail(tr("The download stalled: nothing arrived for %1 seconds.")
                 .arg(m_stallTimeoutMs / 1000.0));
        return;
    default:
        fail(m_reply->errorString());   // offline / DNS / refused / HTTP error
        return;
    }

    if (m_file) {
        m_file->flush();
        m_file->close();
    }

    // Verify checksum before publishing the file.
    if (!m_expectedSha.isEmpty()) {
        const QString got = QString::fromLatin1(m_hash.result().toHex());
        if (got != m_expectedSha) {
            fail(tr("Checksum mismatch — the downloaded model is corrupt."));
            return;
        }
    }

    // Into place in one step, replacing any existing file.
    QString why;
    if (!replaceFile(m_partPath, m_destPath, &why)) {
        fail(tr("Could not finalize the downloaded file: %1").arg(why));
        return;
    }

    cleanup();
    emit finished(true, QString());
}

void ModelDownloader::fail(const QString& msg)
{
    cleanup();
    QFile::remove(m_partPath);   // never leave a partial/corrupt file behind
    emit finished(false, msg);
}

void ModelDownloader::cleanup()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (m_file) {
        if (m_file->isOpen())
            m_file->close();
        m_file->deleteLater();
        m_file = nullptr;
    }
}
