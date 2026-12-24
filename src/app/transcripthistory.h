#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>

// ─────────────────────────────────────────────────────────────────────────────
//  TranscriptHistory — the last texts dictated, newest first, so that one typed
//  into the wrong window (or that could not be typed) can be got back.
//
//  What is dictated is private, so it is kept only while enabled, and only in a
//  file of the user's own that nobody else can read.  Turning it off deletes
//  what was kept.
// ─────────────────────────────────────────────────────────────────────────────
class TranscriptHistory : public QObject
{
    Q_OBJECT
public:
    struct Entry
    {
        QDateTime time;
        QString   text;
    };

    static constexpr int kMaxEntries = 200;   // the oldest go first

    using QObject::QObject;

    // Keep it in the file at `path`, starting with what that holds.  Without a
    // file it lasts as long as this object.  While disabled the file is deleted.
    void setFile(const QString& path);

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);

    const QList<Entry>& entries() const { return m_entries; }

    // Does nothing while disabled, or for a text of nothing but spaces.
    void add(const QString& text);
    void clear();

signals:
    void changed();

private:
    void load();
    void save() const;

    QString      m_path;
    QList<Entry> m_entries;
    bool         m_enabled = false;
};
