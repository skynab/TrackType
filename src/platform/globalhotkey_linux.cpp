// GlobalHotkey on Linux: the desktop's GlobalShortcuts portal in a Wayland
// session that has one (portal_linux.h), else XGrabKey on a dedicated X
// connection and thread, which under XWayland sees the key only in X11 apps.
//
// globalhotkey.h (and with it the Qt headers) comes first: X11's macros
// (None, Bool, ...) would otherwise clash with Qt.
#include "globalhotkey.h"

#include "logging.h"
#include "portal_linux.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QStringList>
#include <QThread>

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <atomic>
#include <chrono>
#include <future>

namespace {

// The X keysym for a Qt key, or NoSymbol.
KeySym qtKeyToKeysym(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return XK_a + (key - Qt::Key_A);
    // Digits, punctuation and the rest of Latin-1: Qt's key code is the
    // character, and so is its keysym.
    if (key > 0x20 && key <= 0xFF) return KeySym(key);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35) return XK_F1 + (key - Qt::Key_F1);
    switch (key) {
        case Qt::Key_Space:      return XK_space;
        case Qt::Key_Escape:     return XK_Escape;
        case Qt::Key_Tab:        return XK_Tab;
        case Qt::Key_Return:     return XK_Return;
        case Qt::Key_Enter:      return XK_KP_Enter;
        case Qt::Key_Backspace:  return XK_BackSpace;
        case Qt::Key_Insert:     return XK_Insert;
        case Qt::Key_Delete:     return XK_Delete;
        case Qt::Key_Home:       return XK_Home;
        case Qt::Key_End:        return XK_End;
        case Qt::Key_PageUp:     return XK_Prior;
        case Qt::Key_PageDown:   return XK_Next;
        case Qt::Key_Left:       return XK_Left;
        case Qt::Key_Up:         return XK_Up;
        case Qt::Key_Right:      return XK_Right;
        case Qt::Key_Down:       return XK_Down;
        case Qt::Key_Pause:      return XK_Pause;
        case Qt::Key_Print:      return XK_Print;
        case Qt::Key_ScrollLock: return XK_Scroll_Lock;
        default:                 return NoSymbol;
    }
}

// How long registerNative() waits for the grab thread to report.
constexpr std::chrono::seconds kGrabTimeout{2};

// Set on the grab thread when the X server refuses a grab (another client
// holds the key); X calls the error handler on the thread that synced.
thread_local bool t_grabRefused = false;

int x11GrabError(Display*, XErrorEvent* e)
{
    if (e->error_code == BadAccess)
        t_grabRefused = true;
    return 0;
}

} // namespace

struct GlobalHotkey::Native
{
    virtual ~Native() = default;
};

namespace {

// The grab thread.  A plain QThread (no Q_OBJECT): it reports to the owner with
// queued calls, which run on the owner's thread and are dropped if the owner
// is gone.  Stopping it (the destructor) releases the grab.
struct GrabThread : QThread
{
    GrabThread(GlobalHotkey* owner, KeySym keysym, unsigned int modmask)
        : owner(owner), keysym(keysym), modmask(modmask) {}

    ~GrabThread() override
    {
        stop.store(true);
        wait();
    }

    void run() override
    {
        Display* dpy = XOpenDisplay(nullptr);
        if (!dpy) {
            grabbed.set_value(false);   // no X display (e.g. pure Wayland)
            return;
        }
        Window root = DefaultRootWindow(dpy);
        const KeyCode kc = XKeysymToKeycode(dpy, keysym);
        if (kc == 0) {                  // not on this keyboard
            XCloseDisplay(dpy);
            grabbed.set_value(false);
            return;
        }

        // Grab with the common lock-modifier combinations so Caps/Num Lock don't
        // defeat the hotkey.
        const unsigned int locks[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
        t_grabRefused = false;
        XErrorHandler old = XSetErrorHandler(x11GrabError);
        for (unsigned int l : locks)
            XGrabKey(dpy, kc, modmask | l, root, False, GrabModeAsync, GrabModeAsync);
        XSync(dpy, False);
        XSetErrorHandler(old);
        if (t_grabRefused) {            // another client holds the key
            for (unsigned int l : locks)
                XUngrabKey(dpy, kc, modmask | l, root);
            XCloseDisplay(dpy);
            grabbed.set_value(false);
            return;
        }
        grabbed.set_value(true);

        GlobalHotkey* const o = owner;
        while (!stop.load()) {
            while (XPending(dpy)) {
                XEvent ev;
                XNextEvent(dpy, &ev);
                if (ev.xkey.keycode != kc)
                    continue;
                if (ev.type == KeyPress) {
                    QMetaObject::invokeMethod(o, [o] { emit o->pressed(); },
                                              Qt::QueuedConnection);
                } else if (ev.type == KeyRelease) {
                    // Filter auto-repeat: a release immediately followed by a
                    // press of the same key at the same time is a repeat.
                    bool repeat = false;
                    if (XPending(dpy)) {
                        XEvent next;
                        XPeekEvent(dpy, &next);
                        if (next.type == KeyPress && next.xkey.keycode == kc
                            && next.xkey.time == ev.xkey.time) {
                            XNextEvent(dpy, &next);   // consume the repeat press
                            repeat = true;
                        }
                    }
                    if (!repeat)
                        QMetaObject::invokeMethod(o, [o] { emit o->released(); },
                                                  Qt::QueuedConnection);
                }
            }
            msleep(15);
        }

        for (unsigned int l : locks)
            XUngrabKey(dpy, kc, modmask | l, root);
        XCloseDisplay(dpy);
    }

    GlobalHotkey* const owner;
    const KeySym        keysym;
    const unsigned int  modmask;
    std::atomic<bool>   stop{false};
    std::promise<bool>  grabbed;   // whether the grab took, once run() knows
};

// The trigger as the XDG shortcuts specification writes it: "CTRL+ALT+d".
QString portalTrigger(KeySym keysym, int mods)
{
    QStringList parts;
    if (mods & Qt::ControlModifier) parts << QStringLiteral("CTRL");
    if (mods & Qt::AltModifier)     parts << QStringLiteral("ALT");
    if (mods & Qt::ShiftModifier)   parts << QStringLiteral("SHIFT");
    if (mods & Qt::MetaModifier)    parts << QStringLiteral("LOGO");
    parts << QString::fromLatin1(XKeysymToString(keysym));
    return parts.join(QLatin1Char('+'));
}

} // namespace

void GlobalHotkey::NativeDeleter::operator()(Native* native) const { delete native; }

bool GlobalHotkey::mapsKey(int key)
{
    return qtKeyToKeysym(key) != NoSymbol;
}

GlobalHotkey::NativePtr GlobalHotkey::registerNative(int key, int mods)
{
    const KeySym ks = qtKeyToKeysym(key);
    if (ks == NoSymbol)
        return nullptr;

    // The desktop asks the user, so whether it took is known only later; one
    // that is refused is logged.
    static const bool portal = Portal::isWaylandSession() && Portal::Hotkey::available();
    if (portal) {
        struct PortalNative : Native
        {
            explicit PortalNative(const QString& trigger)
                : hotkey(trigger, QCoreApplication::translate("TrayMenu", "Start Dictation")) {}
            Portal::Hotkey hotkey;
        };
        auto* native = new PortalNative(portalTrigger(ks, mods));
        connect(&native->hotkey, &Portal::Hotkey::pressed,  this, &GlobalHotkey::pressed);
        connect(&native->hotkey, &Portal::Hotkey::released, this, &GlobalHotkey::released);
        connect(&native->hotkey, &Portal::Hotkey::refused, this, []{
            qCWarning(lcHotkey, "the desktop did not grant the hotkey");
        });
        return NativePtr(native);
    }

    unsigned int m = 0;
    if (mods & Qt::ControlModifier) m |= ControlMask;
    if (mods & Qt::AltModifier)     m |= Mod1Mask;
    if (mods & Qt::ShiftModifier)   m |= ShiftMask;
    if (mods & Qt::MetaModifier)    m |= Mod4Mask;

    struct GrabNative : Native
    {
        GrabNative(GlobalHotkey* owner, KeySym keysym, unsigned int modmask)
            : thread(owner, keysym, modmask) {}
        GrabThread thread;
    };
    auto grab = std::make_unique<GrabNative>(this, ks, m);
    std::future<bool> grabbed = grab->thread.grabbed.get_future();
    grab->thread.start();
    // The grab is the thread's first job; wait for its outcome so a refusal is
    // reported here, not lost on the thread.  (Not taken: the thread is stopped.)
    if (grabbed.wait_for(kGrabTimeout) != std::future_status::ready || !grabbed.get())
        return nullptr;
    return NativePtr(grab.release());
}
