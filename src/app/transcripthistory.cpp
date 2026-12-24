#include "transcripthistory.h"

#include "logging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

void TranscriptHistory::setFile(const QString& path)
{
    m_path = path;
    if (m_enabled)
        load();
    else
        QFile::remove(m_path);   // turned off in some way this did not see
}

void TranscriptHistory::setEnabled(bool enabled)
{
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    if (enabled)
        load();
    else
        clear();
}

void TranscriptHistory::add(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (!m_enabled || trimmed.isEmpty())
        return;
    m_entries.prepend({QDateTime::currentDateTime(), trimmed});
    if (m_entries.size() > kMaxEntries)
        m_entries.resize(kMaxEntries);
    save();
    emit changed();
}

void TranscriptHistory::clear()
{
    m_entries.clear();
    if (!m_path.isEmpty() && QFile::exists(m_path) && !QFile::remove(m_path))
        qCWarning(lcUi, "could not delete the dictation history");
    emit changed();
}

void TranscriptHistory::load()
{
    QFile file(m_path);
    if (m_path.isEmpty() || !file.open(QIODevice::ReadOnly))
        return;
    m_entries.clear();
    const QJsonArray stored = QJsonDocument::fromJson(file.readAll()).array();
    for (const QJsonValue& value : stored) {
        const QString text = value[QLatin1String("text")].toString();
        if (!text.isEmpty() && m_entries.size() < kMaxEntries)
            m_entries.append({QDateTime::fromString(value[QLatin1String("time")].toString(),
                                                    Qt::ISODate), text});
    }
    emit changed();
}

void TranscriptHistory::save() const
{
    if (m_path.isEmpty())
        return;
    QJsonArray stored;
    for (const Entry& e : m_entries)
        stored.append(QJsonObject{{QStringLiteral("time"), e.time.toString(Qt::ISODate)},
                                  {QStringLiteral("text"), e.text}});
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    const QByteArray json = QJsonDocument(stored).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly)
        || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(json) != json.size() || !file.commit())
        qCWarning(lcUi, "could not save the dictation history: %s",
                  qUtf8Printable(file.errorString()));
}
