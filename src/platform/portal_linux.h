#pragma once

#include <QDBusObjectPath>
#include <QObject>
#include <QString>
#include <QVariantMap>

// ─────────────────────────────────────────────────────────────────────────────
//  The desktop portals (xdg-desktop-portal, over D-Bus) that let an app do on
//  Wayland what X11 let every app do: get a global hotkey, and type into other
//  apps.  The desktop asks the user first, so both take their time and may be
//  refused.  Not every desktop has them; available() says.
//
//  Used in Wayland sessions, where X11 (XWayland) reaches X11 apps only.
//
//  `service` is the portals' D-Bus name; the tests pass that of a fake.
// ─────────────────────────────────────────────────────────────────────────────
namespace Portal {

inline constexpr char kService[] = "org.freedesktop.portal.Desktop";

// Whether this is a Wayland session.
bool isWaylandSession();

// A global hotkey, through org.freedesktop.portal.GlobalShortcuts.  Registered
// until destroyed.
class Hotkey : public QObject
{
    Q_OBJECT
public:
    static bool available(const QString& service = QLatin1String(kService));

    // `trigger` is the key asked for, as the XDG shortcuts specification writes
    // it ("CTRL+ALT+d"); the user may pick another in the desktop's dialog.
    // `description` is shown there.
    Hotkey(const QString& trigger, const QString& description,
           const QString& service = QLatin1String(kService), QObject* parent = nullptr);
    ~Hotkey() override;

signals:
    void pressed();
    void released();
    void refused();   // by the user or the desktop; no hotkey then

private slots:
    void onActivated(const QDBusObjectPath& session, const QString& id, qulonglong time,
                     const QVariantMap& options);
    void onDeactivated(const QDBusObjectPath& session, const QString& id, qulonglong time,
                       const QVariantMap& options);

private:
    void bind(const QString& trigger, const QString& description);

    QString m_service;
    QString m_session;   // its object path, once there is one
};

// Key presses into the focused window, through
// org.freedesktop.portal.RemoteDesktop.
class Keyboard : public QObject
{
    Q_OBJECT
public:
    enum class State {
        Idle,      // not asked for yet, or ended by the desktop
        Asking,    // waiting for the user
        Ready,
        Refused,
    };

    static bool available(const QString& service = QLatin1String(kService));

    // `restoreToken` is the last one tokenChanged() gave, so that the user is
    // not asked at every start; empty: they are.
    explicit Keyboard(const QString& restoreToken = QString(),
                      const QString& service = QLatin1String(kService),
                      QObject* parent = nullptr);
    ~Keyboard() override;

    State state() const { return m_state; }

    // Ask for the keyboard, unless that is done or under way.
    void request();

    // Press and release the key for the X11 keysym `keysym`, `modifier` held if
    // not 0.  Only when Ready.  Returns at once; the desktop keeps the order.
    void tap(int keysym, int modifier = 0);

signals:
    void stateChanged();
    void tokenChanged(const QString& token);

private slots:
    void onClosed();

private:
    void setState(State state);
    void selectDevices();
    void startSession();
    void key(int keysym, bool down);

    QString m_service;
    QString m_token;
    QString m_session;
    State   m_state = State::Idle;
};

} // namespace Portal
