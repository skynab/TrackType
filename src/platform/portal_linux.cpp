#include "portal_linux.h"

#include "portalrequest_linux.h"

#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QUuid>

#include <utility>

namespace {

constexpr char kPath[]           = "/org/freedesktop/portal/desktop";
constexpr char kShortcuts[]      = "org.freedesktop.portal.GlobalShortcuts";
constexpr char kRemoteDesktop[]  = "org.freedesktop.portal.RemoteDesktop";
constexpr char kRequest[]        = "org.freedesktop.portal.Request";
constexpr char kSession[]        = "org.freedesktop.portal.Session";
constexpr char kShortcutId[]     = "dictate";
constexpr uint kKeyboardDevice   = 1;   // RemoteDesktop's device types
constexpr uint kUntilRevoked     = 2;   // persist_mode
constexpr int  kProbeTimeoutMs   = 3000;   // the portal may have to be started

QDBusConnection bus() { return QDBusConnection::sessionBus(); }

QDBusMessage portalCall(const QString& service, const char* interface, const char* method,
                        const QVariantList& arguments)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        service, QLatin1String(kPath), QLatin1String(interface), QLatin1String(method));
    call.setArguments(arguments);
    return call;
}

QString newToken()
{
    return QStringLiteral("tracktype_") + QUuid::createUuid().toString(QUuid::Id128);
}

// Tell the portal which app this is, by its .desktop file: it cannot tell by
// itself for one that is not sandboxed.  Portals before 1.20 do not know the
// call, which does no harm.  It has to come before any other.
void registerApp(const QString& service)
{
    static bool done = false;
    if (done)
        return;
    done = true;
    bus().asyncCall(portalCall(service, "org.freedesktop.host.portal.Registry", "Register",
                               {QStringLiteral("TrackType"), QVariantMap()}));
}

// Whether the portal has `interface`.  Waits for the answer.
bool hasInterface(const QString& service, const char* interface)
{
    if (!bus().isConnected())
        return false;
    registerApp(service);
    const QDBusMessage reply = bus().call(
        portalCall(service, "org.freedesktop.DBus.Properties", "Get",
                   {QLatin1String(interface), QStringLiteral("version")}),
        QDBus::Block, kProbeTimeoutMs);
    return reply.type() == QDBusMessage::ReplyMessage;
}

// The new session's path in the answer to CreateSession: a string by the
// specification, an object path from some portals.
QString sessionPath(const QVariantMap& results)
{
    const QVariant handle = results.value(QStringLiteral("session_handle"));
    return handle.canConvert<QDBusObjectPath>() && handle.userType() != QMetaType::QString
        ? handle.value<QDBusObjectPath>().path() : handle.toString();
}

void closeSession(const QString& service, const QString& session)
{
    if (!session.isEmpty())
        bus().asyncCall(QDBusMessage::createMethodCall(service, session, QLatin1String(kSession),
                                                       QStringLiteral("Close")));
}

} // namespace

QDBusArgument& operator<<(QDBusArgument& arg, const PortalShortcut& shortcut)
{
    arg.beginStructure();
    arg << shortcut.id << shortcut.options;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, PortalShortcut& shortcut)
{
    arg.beginStructure();
    arg >> shortcut.id >> shortcut.options;
    arg.endStructure();
    return arg;
}

// ── One request ───────────────────────────────────────────────────────────────

PortalRequest::PortalRequest(const QString& service, const char* interface, const char* method,
                             QVariantList arguments, QVariantMap options, QObject* parent,
                             Answer answer)
    : QObject(parent)
    , m_answer(std::move(answer))
{
    const QString token = newToken();
    options.insert(QStringLiteral("handle_token"), token);
    arguments << options;

    // The answer comes as a signal from an object whose path is known
    // beforehand, so that it cannot come before this listens.
    QString sender = bus().baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    bus().connect(service, QStringLiteral("%1/request/%2/%3").arg(QLatin1String(kPath), sender, token),
                  QLatin1String(kRequest), QStringLiteral("Response"),
                  this, SLOT(onResponse(uint,QVariantMap)));

    auto* call = new QDBusPendingCallWatcher(
        bus().asyncCall(portalCall(service, interface, method, arguments)), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, method](QDBusPendingCallWatcher* w){
        if (!w->isError())
            return;   // the answer follows
        qCWarning(lcPortal, "%s failed: %s", method, qUtf8Printable(w->error().message()));
        onResponse(2, {});
    });
}

void PortalRequest::onResponse(uint code, const QVariantMap& results)
{
    if (!m_answer)
        return;
    const Answer answer = std::exchange(m_answer, nullptr);
    deleteLater();
    answer(code == 0, results);
}

namespace Portal {

bool isWaylandSession()
{
    return !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
}

// ── Hotkey ────────────────────────────────────────────────────────────────────

bool Hotkey::available(const QString& service)
{
    return hasInterface(service, kShortcuts);
}

Hotkey::Hotkey(const QString& trigger, const QString& description, const QString& service,
               QObject* parent)
    : QObject(parent)
    , m_service(service)
{
    qDBusRegisterMetaType<PortalShortcut>();
    qDBusRegisterMetaType<QList<PortalShortcut>>();

    bus().connect(m_service, QLatin1String(kPath), QLatin1String(kShortcuts),
                  QStringLiteral("Activated"), this,
                  SLOT(onActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    bus().connect(m_service, QLatin1String(kPath), QLatin1String(kShortcuts),
                  QStringLiteral("Deactivated"), this,
                  SLOT(onDeactivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));

    new PortalRequest(m_service, kShortcuts, "CreateSession", {},
                      {{QStringLiteral("session_handle_token"), newToken()}}, this,
                      [this, trigger, description](bool ok, const QVariantMap& results){
        m_session = ok ? sessionPath(results) : QString();
        if (m_session.isEmpty())
            emit refused();
        else
            bind(trigger, description);
    });
}

Hotkey::~Hotkey()
{
    closeSession(m_service, m_session);
}

void Hotkey::bind(const QString& trigger, const QString& description)
{
    const QList<PortalShortcut> shortcuts{{QLatin1String(kShortcutId),
        {{QStringLiteral("description"), description},
         {QStringLiteral("preferred_trigger"), trigger}}}};
    new PortalRequest(m_service, kShortcuts, "BindShortcuts",
                      {QVariant::fromValue(QDBusObjectPath(m_session)),
                       QVariant::fromValue(shortcuts), QString()},
                      {}, this, [this](bool ok, const QVariantMap&){
        if (!ok)
            emit refused();
    });
}

void Hotkey::onActivated(const QDBusObjectPath& session, const QString& id, qulonglong,
                         const QVariantMap&)
{
    if (session.path() == m_session && id == QLatin1String(kShortcutId))
        emit pressed();
}

void Hotkey::onDeactivated(const QDBusObjectPath& session, const QString& id, qulonglong,
                           const QVariantMap&)
{
    if (session.path() == m_session && id == QLatin1String(kShortcutId))
        emit released();
}

// ── Keyboard ──────────────────────────────────────────────────────────────────

bool Keyboard::available(const QString& service)
{
    return hasInterface(service, kRemoteDesktop);
}

Keyboard::Keyboard(const QString& restoreToken, const QString& service, QObject* parent)
    : QObject(parent)
    , m_service(service)
    , m_token(restoreToken)
{
}

Keyboard::~Keyboard()
{
    closeSession(m_service, m_session);
}

void Keyboard::setState(State state)
{
    if (state == m_state)
        return;
    m_state = state;
    emit stateChanged();
}

void Keyboard::request()
{
    if (m_state == State::Asking || m_state == State::Ready)
        return;
    setState(State::Asking);
    new PortalRequest(m_service, kRemoteDesktop, "CreateSession", {},
                      {{QStringLiteral("session_handle_token"), newToken()}}, this,
                      [this](bool ok, const QVariantMap& results){
        m_session = ok ? sessionPath(results) : QString();
        if (m_session.isEmpty()) {
            setState(State::Refused);
            return;
        }
        bus().connect(m_service, m_session, QLatin1String(kSession), QStringLiteral("Closed"),
                      this, SLOT(onClosed()));
        selectDevices();
    });
}

void Keyboard::selectDevices()
{
    QVariantMap options{{QStringLiteral("types"), kKeyboardDevice},
                        {QStringLiteral("persist_mode"), kUntilRevoked}};
    if (!m_token.isEmpty())
        options.insert(QStringLiteral("restore_token"), m_token);
    new PortalRequest(m_service, kRemoteDesktop, "SelectDevices",
                      {QVariant::fromValue(QDBusObjectPath(m_session))}, options, this,
                      [this](bool ok, const QVariantMap&){
        if (ok)
            startSession();
        else
            setState(State::Refused);
    });
}

void Keyboard::startSession()
{
    new PortalRequest(m_service, kRemoteDesktop, "Start",
                      {QVariant::fromValue(QDBusObjectPath(m_session)), QString()}, {}, this,
                      [this](bool ok, const QVariantMap& results){
        // The user may allow the session but not the keyboard.
        const bool keyboard =
            results.value(QStringLiteral("devices")).toUInt() & kKeyboardDevice;
        // Each token is good for one start: the next one needs the new one.
        const QString token = results.value(QStringLiteral("restore_token")).toString();
        if (ok && token != m_token) {
            m_token = token;
            emit tokenChanged(token);
        }
        setState(ok && keyboard ? State::Ready : State::Refused);
    });
}

// The user stopped it from the desktop, say.  It can be asked for again.
void Keyboard::onClosed()
{
    m_session.clear();
    setState(State::Idle);
}

void Keyboard::key(int keysym, bool down)
{
    // Not waited for: one round trip per key would make typing slow.
    bus().asyncCall(portalCall(m_service, kRemoteDesktop, "NotifyKeyboardKeysym",
                               {QVariant::fromValue(QDBusObjectPath(m_session)), QVariantMap(),
                                keysym, uint(down)}));
}

void Keyboard::tap(int keysym, int modifier)
{
    if (m_state != State::Ready)
        return;
    if (modifier) key(modifier, true);
    key(keysym, true);
    key(keysym, false);
    if (modifier) key(modifier, false);
}

} // namespace Portal
