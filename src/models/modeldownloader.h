#pragma once

#include <QObject>
#include <QString>
#include <QCryptographicHash>

QT_BEGIN_NAMESPACE
class QNetworkAccessManager;
class QNetworkReply;
class QFile;
QT_END_NAMESPACE

// Downloads a single file via QNetworkAccessManager: streams to a ".part" temp
// file, reports progress, verifies a SHA-256 checksum, and renames into place on
// success.  Network failures (offline, DNS, refused, HTTP error, or a server
// that stops sending for kStallTimeoutMs) are reported through
// finished(false, …) rather than crashing or waiting forever.
//
// The file at the destination, if any, stays as it was until a verified copy
// replaces it in one step: a failed or canceled download never loses it.
class ModelDownloader : public QObject
{
    Q_OBJECT
public:
    explicit ModelDownloader(QObject* parent = nullptr);
    ~ModelDownloader() override;

    // Download `url` to `destPath`.  Written atomically: streamed to
    // destPath + ".part", then renamed on success.  `expectedSha256` (lowercase
    // hex) is verified before the rename; pass empty to skip verification.
    // Only one download at a time per instance.
    void start(const QString& url, const QString& destPath,
               const QString& expectedSha256 = QString());

    // Stop the download.  Before returning, the partial file is deleted and
    // finished(false, …) is emitted.
    void cancel();

    // A download that receives nothing for this long fails, so a dead
    // connection cannot leave the progress dialog up forever.  Tests shorten
    // it; it applies to the next start().
    static constexpr int kStallTimeoutMs = 30000;
    void setStallTimeout(int ms) { m_stallTimeoutMs = ms; }

signals:
    // total is -1 when the server does not advertise a content length.
    void progress(qint64 received, qint64 total);
    // ok == true → file is in place and verified; otherwise error is non-empty.
    void finished(bool ok, const QString& error);

private slots:
    void onReadyRead();
    void onReplyFinished();

private:
    void fail(const QString& msg);
    void cleanup();

    QNetworkAccessManager* m_nam   = nullptr;
    QNetworkReply*         m_reply = nullptr;
    QFile*                 m_file  = nullptr;
    QString                m_destPath;
    QString                m_partPath;
    QString                m_expectedSha;
    QCryptographicHash     m_hash{QCryptographicHash::Sha256};
    int                    m_stallTimeoutMs = kStallTimeoutMs;
};
