#pragma once

#include <QDBusArgument>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

// What portal_linux.cpp is made of; the tests' fake portal reads it too.

// A shortcut as BindShortcuts takes it: (sa{sv}).
struct PortalShortcut
{
    QString     id;
    QVariantMap options;
};
Q_DECLARE_METATYPE(PortalShortcut)
QDBusArgument& operator<<(QDBusArgument& arg, const PortalShortcut& shortcut);
const QDBusArgument& operator>>(const QDBusArgument& arg, PortalShortcut& shortcut);

// One call to a portal: these answer later, once the user has, with a signal.
// Deletes itself after `answer`, which is not called if `parent` goes first.
class PortalRequest : public QObject
{
    Q_OBJECT
public:
    using Answer = std::function<void(bool ok, const QVariantMap& results)>;

    // `options` are the call's last argument, after `arguments`.
    PortalRequest(const QString& service, const char* interface, const char* method,
                  QVariantList arguments, QVariantMap options, QObject* parent, Answer answer);

private slots:
    void onResponse(uint code, const QVariantMap& results);

private:
    Answer m_answer;
};
