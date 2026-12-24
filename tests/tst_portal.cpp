#include <QtTest>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QMutex>
#include <QThread>

#include <memory>

#include "portal_linux.h"
#include "portalrequest_linux.h"

// The Portal classes against a fake portal: the calls made, in which order and
// with what, and the answers followed.  How a real desktop types is not tested.
namespace {
const QString kFake = QStringLiteral("app.tracktype.FakePortal");
const QString kDesktop = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kSessionPath = kDesktop + QStringLiteral("/session/fake/1");

// What the fake was asked and how it answers, shared with its thread.
struct FakeState
{
    QMutex      mutex;
    QStringList calls;
    uint        startCode = 0;
    void log(const QString& call) { QMutexLocker lock(&mutex); calls << call; }
    QStringList seen() { QMutexLocker lock(&mutex); return calls; }
};
FakeState* g_state = nullptr;

QDBusConnection fakeBus() { return QDBusConnection(QStringLiteral("fake")); }

// Answer a request as portals do: its path now, the results by a signal.
QDBusObjectPath answer(const QDBusMessage& call, const QVariantMap& options, uint code,
                       const QVariantMap& results)
{
    const QString sender = call.service().mid(1).replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString path = QStringLiteral("%1/request/%2/%3").arg(kDesktop, sender,
        options.value(QStringLiteral("handle_token")).toString());
    QDBusMessage response = QDBusMessage::createSignal(
        path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"));
    response << code << results;
    fakeBus().send(response);
    return QDBusObjectPath(path);
}
} // namespace

class FakeShortcuts : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.GlobalShortcuts")
    Q_PROPERTY(uint version READ version)
public:
    explicit FakeShortcuts(QObject* parent) : QDBusAbstractAdaptor(parent) {}
    uint version() const { return 1; }
public slots:
    QDBusObjectPath CreateSession(const QVariantMap& options, const QDBusMessage& call)
    {
        g_state->log(QStringLiteral("create"));
        return answer(call, options, 0, {{QStringLiteral("session_handle"), kSessionPath}});
    }
    QDBusObjectPath BindShortcuts(const QDBusObjectPath& session,
                                  const QList<PortalShortcut>& shortcuts, const QString&,
                                  const QVariantMap& options, const QDBusMessage& call)
    {
        g_state->log(QStringLiteral("bind %1 %2 %3").arg(session.path(), shortcuts.value(0).id,
            shortcuts.value(0).options.value(QStringLiteral("preferred_trigger")).toString()));
        return answer(call, options, g_state->startCode, {});
    }
};

class FakeRemoteDesktop : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.RemoteDesktop")
    Q_PROPERTY(uint version READ version)
public:
    explicit FakeRemoteDesktop(QObject* parent) : QDBusAbstractAdaptor(parent) {}
    uint version() const { return 2; }
public slots:
    QDBusObjectPath CreateSession(const QVariantMap& options, const QDBusMessage& call)
    {
        g_state->log(QStringLiteral("create"));
        return answer(call, options, 0, {{QStringLiteral("session_handle"), kSessionPath}});
    }
    QDBusObjectPath SelectDevices(const QDBusObjectPath&, const QVariantMap& options,
                                  const QDBusMessage& call)
    {
        g_state->log(QStringLiteral("select %1 %2")
            .arg(options.value(QStringLiteral("types")).toUInt())
            .arg(options.value(QStringLiteral("restore_token")).toString()));
        return answer(call, options, 0, {});
    }
    QDBusObjectPath Start(const QDBusObjectPath&, const QString&, const QVariantMap& options,
                          const QDBusMessage& call)
    {
        g_state->log(QStringLiteral("start"));
        return answer(call, options, g_state->startCode,
                      {{QStringLiteral("devices"), 1u},
                       {QStringLiteral("restore_token"), QStringLiteral("next")}});
    }
    void NotifyKeyboardKeysym(const QDBusObjectPath&, const QVariantMap&, int keysym, uint state)
    {
        g_state->log(QStringLiteral("key %1 %2").arg(keysym, 0, 16).arg(state));
    }
};

class PortalTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanupTestCase();

    void missingPortalIsNotAvailable();
    void hotkeyIsBoundAndFollowed();
    void refusedHotkeyIsReported();
    void keyboardTypesOnceAllowed();
    void refusedKeyboardStaysQuiet();
    void closedSessionCanBeAskedForAgain();

private:
    void signalFromPortal(const QString& path, const QString& interface, const QString& name,
                          const QVariantList& arguments = {});

    FakeState m_state;
    QThread   m_thread;
    QObject*  m_fake = nullptr;
};

void PortalTest::initTestCase()
{
    if (!QDBusConnection::sessionBus().isConnected())
        QSKIP("no D-Bus session (run under dbus-run-session)");
    qDBusRegisterMetaType<PortalShortcut>();
    qDBusRegisterMetaType<QList<PortalShortcut>>();
    g_state = &m_state;
    // On a thread of its own: available() blocks this one until it answers.
    m_thread.start();
    m_fake = new QObject;
    new FakeShortcuts(m_fake);
    new FakeRemoteDesktop(m_fake);
    m_fake->moveToThread(&m_thread);
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                                        QStringLiteral("fake"));
    QVERIFY(bus.registerObject(kDesktop, m_fake));
    QVERIFY(bus.registerService(kFake));
}

void PortalTest::init()
{
    QMutexLocker lock(&m_state.mutex);
    m_state.calls.clear();
    m_state.startCode = 0;
}

void PortalTest::cleanupTestCase()
{
    if (m_fake)
        m_fake->deleteLater();
    m_thread.quit();
    m_thread.wait();
    QDBusConnection::disconnectFromBus(QStringLiteral("fake"));
}

void PortalTest::signalFromPortal(const QString& path, const QString& interface,
                                  const QString& name, const QVariantList& arguments)
{
    QDBusMessage signal = QDBusMessage::createSignal(path, interface, name);
    signal.setArguments(arguments);
    QVERIFY(fakeBus().send(signal));
}

void PortalTest::missingPortalIsNotAvailable()
{
    QVERIFY(!Portal::Hotkey::available(QStringLiteral("app.tracktype.Nobody")));
    QVERIFY(Portal::Hotkey::available(kFake));
    QVERIFY(Portal::Keyboard::available(kFake));
}

void PortalTest::hotkeyIsBoundAndFollowed()
{
    Portal::Hotkey hotkey(QStringLiteral("CTRL+ALT+d"), QStringLiteral("Dictate"), kFake);
    QSignalSpy pressed(&hotkey, &Portal::Hotkey::pressed);
    QSignalSpy released(&hotkey, &Portal::Hotkey::released);
    QTRY_COMPARE(m_state.seen(), (QStringList{QStringLiteral("create"),
        QStringLiteral("bind %1 dictate CTRL+ALT+d").arg(kSessionPath)}));

    const QString interface = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");
    const auto arguments = [](const QString& session) {
        return QVariantList{QVariant::fromValue(QDBusObjectPath(session)),
                            QStringLiteral("dictate"), qulonglong(1), QVariantMap()};
    };
    // Another app's session is not ours.
    signalFromPortal(kDesktop, interface, QStringLiteral("Activated"),
                     arguments(kDesktop + QStringLiteral("/session/other/1")));
    signalFromPortal(kDesktop, interface, QStringLiteral("Activated"), arguments(kSessionPath));
    signalFromPortal(kDesktop, interface, QStringLiteral("Deactivated"), arguments(kSessionPath));
    QTRY_COMPARE(released.count(), 1);
    QCOMPARE(pressed.count(), 1);
}

void PortalTest::refusedHotkeyIsReported()
{
    m_state.startCode = 1;
    Portal::Hotkey hotkey(QStringLiteral("F9"), QString(), kFake);
    QSignalSpy refused(&hotkey, &Portal::Hotkey::refused);
    QTRY_COMPARE(refused.count(), 1);
}

void PortalTest::keyboardTypesOnceAllowed()
{
    Portal::Keyboard keyboard(QStringLiteral("last"), kFake);
    QSignalSpy token(&keyboard, &Portal::Keyboard::tokenChanged);
    keyboard.tap('a');   // not yet: dropped
    keyboard.request();
    keyboard.request();
    QCOMPARE(keyboard.state(), Portal::Keyboard::State::Asking);
    QTRY_COMPARE(keyboard.state(), Portal::Keyboard::State::Ready);
    QCOMPARE(token.count(), 1);
    QCOMPARE(token.at(0).at(0).toString(), QStringLiteral("next"));

    keyboard.tap('v', 0xffe3);
    QTRY_COMPARE(m_state.seen(), (QStringList{
        QStringLiteral("create"), QStringLiteral("select 1 last"), QStringLiteral("start"),
        QStringLiteral("key ffe3 1"), QStringLiteral("key 76 1"),
        QStringLiteral("key 76 0"), QStringLiteral("key ffe3 0")}));
}

void PortalTest::refusedKeyboardStaysQuiet()
{
    m_state.startCode = 1;
    Portal::Keyboard keyboard(QString(), kFake);
    keyboard.request();
    QTRY_COMPARE(keyboard.state(), Portal::Keyboard::State::Refused);
}

void PortalTest::closedSessionCanBeAskedForAgain()
{
    Portal::Keyboard keyboard(QString(), kFake);
    keyboard.request();
    QTRY_COMPARE(keyboard.state(), Portal::Keyboard::State::Ready);
    signalFromPortal(kSessionPath, QStringLiteral("org.freedesktop.portal.Session"),
                     QStringLiteral("Closed"));
    QTRY_COMPARE(keyboard.state(), Portal::Keyboard::State::Idle);
    keyboard.request();
    QTRY_COMPARE(keyboard.state(), Portal::Keyboard::State::Ready);
}

QTEST_GUILESS_MAIN(PortalTest)
#include "tst_portal.moc"
