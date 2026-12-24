#include "updatechecker.h"

#include "logging.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QVersionNumber>

#include <chrono>

namespace {
constexpr int    kTimeoutMs = 15000;
constexpr qint64 kMaxAnswer = 1024 * 1024;

// "v1.2.0" or "1.2.0"; null for anything else, such as "v1.2.0-beta".
QVersionNumber parseVersion(QString tag)
{
    if (tag.startsWith(QLatin1Char('v')))
        tag.remove(0, 1);
    qsizetype end = 0;
    const QVersionNumber version = QVersionNumber::fromString(tag, &end);
    return end == tag.size() ? version.normalized() : QVersionNumber();
}
} // namespace

UpdateChecker::UpdateChecker(const QString& current, const QUrl& feed, QObject* parent)
    : QObject(parent)
    , m_current(current)
    , m_feed(feed)
    , m_nam(new QNetworkAccessManager(this))
{
    m_daily.setInterval(std::chrono::hours(24));
    connect(&m_daily, &QTimer::timeout, this, &UpdateChecker::check);
}

QUrl UpdateChecker::defaultFeed()
{
    return QUrl(QStringLiteral("https://api.github.com/repos/skynab/TrackType/releases/latest"));
}

void UpdateChecker::setEnabled(bool enabled)
{
    if (enabled == m_daily.isActive())
        return;
    if (!enabled) {
        m_daily.stop();
        return;
    }
    m_daily.start();
    check();
}

void UpdateChecker::check()
{
    QNetworkRequest request(m_feed);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("TrackType"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kTimeoutMs);
    QNetworkReply* reply = m_nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply]{
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            qCInfo(lcUpdate, "could not check for updates: %s",
                   qUtf8Printable(reply->errorString()));
            return;
        }
        const auto release = newerRelease(reply->read(kMaxAnswer), m_current);
        if (release && m_daily.isActive())   // not turned off meanwhile
            emit updateAvailable(release->version, release->page);
    });
}

std::optional<UpdateChecker::Release> UpdateChecker::newerRelease(const QByteArray& json,
                                                                  const QString& current)
{
    const QJsonObject release = QJsonDocument::fromJson(json).object();
    if (release.value(QLatin1String("draft")).toBool()
        || release.value(QLatin1String("prerelease")).toBool())
        return std::nullopt;
    const QVersionNumber version =
        parseVersion(release.value(QLatin1String("tag_name")).toString());
    if (version.isNull() || version <= parseVersion(current))
        return std::nullopt;
    // Opened in the browser, so nothing but a GitHub page.
    const QUrl page(release.value(QLatin1String("html_url")).toString());
    if (page.scheme() != QLatin1String("https") || page.host() != QLatin1String("github.com"))
        return std::nullopt;
    // As tagged: normalized() drops trailing zeros.
    QString shown = release.value(QLatin1String("tag_name")).toString();
    if (shown.startsWith(QLatin1Char('v')))
        shown.remove(0, 1);
    return Release{shown, page};
}
