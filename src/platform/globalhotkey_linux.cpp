// GlobalHotkey on Linux: XGrabKey on a dedicated X connection and thread
// (X11 / XWayland only — pure Wayland has no global-hotkey API).
//
// globalhotkey.h (and with it the Qt headers) comes first: X11's macros
// (None, Bool, ...) would otherwise clash with Qt.
#include "globalhotkey.h"

#include <QMetaObject>
#include <QThread>

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <atomic>

namespace {

KeySym qtKeyToKeysym(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return XK_a + (key - Qt::Key_A);
    if (key >= Qt::Key_0 && key <= Qt::Key_9) return XK_0 + (key - Qt::Key_0);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12) return XK_F1 + (key - Qt::Key_F1);
    switch (key) {
        case Qt::Key_Space:  return XK_space;
        case Qt::Key_Escape: return XK_Escape;
        default: return NoSymbol;
    }
}

int x11SilentError(Display*, XErrorEvent*) { return 0; }

} // namespace

// The grab thread.  A plain QThread (no Q_OBJECT): it reports to the owner with
// queued calls, which run on the owner's thread and are dropped if the owner
// is gone.  Stopping it (the destructor) releases the grab.
struct GlobalHotkey::Native : QThread
{
    Native(GlobalHotkey* owner, KeySym keysym, unsigned int modmask)
        : owner(owner), keysym(keysym), modmask(modmask) {}

    ~Native() override
    {
        stop.store(true);
        wait();
    }

    void run() override
    {
        Display* dpy = XOpenDisplay(nullptr);
        if (!dpy)
            return;
        Window root = DefaultRootWindow(dpy);
        const KeyCode kc = XKeysymToKeycode(dpy, keysym);
        if (kc == 0) { XCloseDisplay(dpy); return; }

        // Grab with the common lock-modifier combinations so Caps/Num Lock don't
        // defeat the hotkey.
        const unsigned int locks[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
        XErrorHandler old = XSetErrorHandler(x11SilentError);
        for (unsigned int l : locks)
            XGrabKey(dpy, kc, modmask | l, root, False, GrabModeAsync, GrabModeAsync);
        XSync(dpy, False);
        XSetErrorHandler(old);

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
};

void GlobalHotkey::NativeDeleter::operator()(Native* native) const { delete native; }

GlobalHotkey::NativePtr GlobalHotkey::registerNative(int key, int mods)
{
    const KeySym ks = qtKeyToKeysym(key);
    if (ks == NoSymbol)
        return nullptr;
    unsigned int m = 0;
    if (mods & Qt::ControlModifier) m |= ControlMask;
    if (mods & Qt::AltModifier)     m |= Mod1Mask;
    if (mods & Qt::ShiftModifier)   m |= ShiftMask;
    if (mods & Qt::MetaModifier)    m |= Mod4Mask;

    NativePtr native(new Native(this, ks, m));
    native->start();
    return native;
}
