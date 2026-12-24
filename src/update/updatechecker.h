#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <optional>

QT_BEGIN_NAMESPACE
class QNetworkAccessManager;
QT_END_NAMESPACE

// ─────────────────────────────────────────────────────────────────────────────
//  UpdateChecker — asks GitHub, once a day while enabled, whether a newer
//  version of TrackType has been released.  It only says so: the user downloads
//  and installs it.  The request says nothing about the user or this version.
//
//  A check that fails (offline, or nothing released yet) is only logged.
// ─────────────────────────────────────────────────────────────────────────────
class UpdateChecker : public QObject
{
    Q_OBJECT
public:
    struct Release
    {
        QString version;   // "1.2.0"
        QUrl    page;      // where to get it
    };

    // `current` is the version running; `feed` GitHub's latest-release URL.
    explicit UpdateChecker(const QString& current, const QUrl& feed = defaultFeed(),
                           QObject* parent = nullptr);

    // Enabling checks at once, then daily.
    void setEnabled(bool enabled);

    // The release `json` (GitHub's answer) describes, if it is newer than
    // `current`, meant for everyone, and its page is on GitHub.
    static std::optional<Release> newerRelease(const QByteArray& json, const QString& current);

    static QUrl defaultFeed();

signals:
    void updateAvailable(const QString& version, const QUrl& page);

private:
    void check();

    QString                m_current;
    QUrl                   m_feed;
    QNetworkAccessManager* m_nam;
    QTimer                 m_daily;
};
