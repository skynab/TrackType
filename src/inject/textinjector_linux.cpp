// KeyboardOutput on Linux: in a Wayland session the desktop's RemoteDesktop
// portal, if it has one and the user allows it (XTest reaches only X11 apps
// there); otherwise X11 XTest, with a best-effort uinput fallback when there is
// no X display.  Both stay open between calls: one X connection, and
// one virtual keyboard device that is created only if there is no X display.
//
// textinjector.h (and with it the Qt headers) comes first: X11's macros
// (None, Bool, ...) would otherwise clash with Qt.
#include "textinjector.h"

#include "appsettings.h"
#include "logging.h"
#include "portal_linux.h"

#include <QList>
#include <QSettings>
#include <QString>

#include "x11typing.h"

#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

#include <linux/uinput.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <cerrno>
#include <cstring>
#include <type_traits>

static_assert(std::is_same_v<X11Typing::KeySym, KeySym>, "X11Typing::KeySym must be X11's KeySym");

namespace {

// ── X11 ──────────────────────────────────────────────────────
KeySym keysymForCodepoint(uint cp)
{
    switch (cp) {
        case '\n': case '\r': return XK_Return;
        case '\t':            return XK_Tab;
        case '\b':            return XK_BackSpace;
        default: break;
    }
    if (cp < 0x100)
        return KeySym(cp);
    return KeySym(0x01000000UL | cp);   // X11 Unicode keysym range
}

// Keystrokes through XTest on one X connection, opened at first use (and tried
// again at each call until there is a display).
class X11Keyboard
{
public:
    X11Keyboard() = default;
    X11Keyboard(const X11Keyboard&) = delete;
    X11Keyboard& operator=(const X11Keyboard&) = delete;
    ~X11Keyboard() { if (m_dpy) XCloseDisplay(m_dpy); }

    // Whether there is an X display to type into.
    bool available() { return display() != nullptr; }

    // Type via XTest: with the keys that type each character where the
    // keyboard has them, otherwise through spare keycodes remapped to them
    // (X11Typing plans which).  Returns false if there is no X display, or a
    // character is not on the keyboard and there is no spare keycode.
    bool type(const QString& text);

    // Press `key` (with `mod` held, if non-zero) `repeat` times.  Returns false
    // if there is no X display.
    bool chord(KeySym mod, KeySym key, int repeat);

private:
    // The connection, with the events that queued since the last call read;
    // nullptr when there is no X display.
    Display* display();

    Display* m_dpy = nullptr;
    bool     m_reportedNoDisplay = false;   // logged once, not at every call
    bool     m_reportedNoSpare   = false;
};

Display* X11Keyboard::display()
{
    if (!m_dpy)
        m_dpy = XOpenDisplay(nullptr);
    if (!m_dpy) {
        if (!m_reportedNoDisplay) {
            m_reportedNoDisplay = true;
            qCInfo(lcInject, "no X display; typing through /dev/uinput (ASCII only)");
        }
        return nullptr;
    }

    // Every client receives MappingNotify when the keyboard mapping changes,
    // selected or not; type() causes two per character.  Read them so they do
    // not pile up in Xlib's queue, and so XKeysymToKeycode sees the current
    // layout rather than the one at connection time.
    while (XPending(m_dpy)) {
        XEvent ev;
        XNextEvent(m_dpy, &ev);
        if (ev.type == MappingNotify)
            XRefreshKeyboardMapping(&ev.xmapping);
    }
    return m_dpy;
}

bool X11Keyboard::type(const QString& text)
{
    Display* dpy = display();
    if (!dpy)
        return false;

    // The keyboard as it is now (one round trip): the layout may have changed.
    int minKc = 0, maxKc = 0;
    XDisplayKeycodes(dpy, &minKc, &maxKc);
    int per = 0;
    KeySym* map = XGetKeyboardMapping(dpy, KeyCode(minKc), maxKc - minKc + 1, &per);
    if (!map)
        return false;
    const KeyCode shiftKc = XKeysymToKeycode(dpy, XK_Shift_L);
    X11Typing::Keyboard keyboard = X11Typing::Keyboard::fromCoreMap(
        map, minKc, maxKc, per, shiftKc != 0);
    XFree(map);

    // Keys type what the map says only in the first layout group; in another
    // one (a second layout switched to) everything goes through spares.
    XkbStateRec state;
    if (XkbGetState(dpy, XkbUseCoreKbd, &state) != Success || state.group != 0)
        keyboard.keys.clear();

    QList<X11Typing::KeySym> keysyms;
    const auto ucs4 = text.toUcs4();
    keysyms.reserve(ucs4.size());
    for (uint cp : ucs4)
        keysyms << keysymForCodepoint(cp);

    const X11Typing::Plan plan = X11Typing::plan(keysyms, keyboard);
    if (plan.dropped > 0) {   // only when there is no spare keycode
        if (!m_reportedNoSpare) {
            m_reportedNoSpare = true;
            qCWarning(lcInject, "no spare X keycode to type through; trying /dev/uinput");
        }
        return false;
    }

    for (qsizetype i = 0; i < plan.steps.size(); ++i) {
        const X11Typing::Step& step = plan.steps.at(i);
        if (!step.remaps.isEmpty()) {
            // The same keysym at both levels, so Shift (held or not) cannot
            // change what the key types.
            for (const auto& [keycode, keysym] : step.remaps) {
                KeySym both[2] = { KeySym(keysym), KeySym(keysym) };
                XChangeKeyboardMapping(dpy, keycode, 2, both, 1);
            }
            XSync(dpy, False);   // the server has the new keys before they are pressed
        }
        for (const X11Typing::Key& key : step.presses) {
            if (key.shift) XTestFakeKeyEvent(dpy, shiftKc, True, CurrentTime);
            XTestFakeKeyEvent(dpy, KeyCode(key.keycode), True,  CurrentTime);
            XTestFakeKeyEvent(dpy, KeyCode(key.keycode), False, CurrentTime);
            if (key.shift) XTestFakeKeyEvent(dpy, shiftKc, False, CurrentTime);
        }
        // Pressed before the next step remaps the same spares.
        if (i + 1 < plan.steps.size())
            XSync(dpy, False);
    }

    if (plan.usedSpares.isEmpty()) {
        XFlush(dpy);
        return true;
    }
    for (int keycode : plan.usedSpares) {
        KeySym none[2] = { NoSymbol, NoSymbol };
        XChangeKeyboardMapping(dpy, keycode, 2, none, 1);
    }
    XSync(dpy, False);
    return true;
}

bool X11Keyboard::chord(KeySym mod, KeySym key, int repeat)
{
    Display* dpy = display();
    if (!dpy)
        return false;
    const KeyCode modKc = mod ? XKeysymToKeycode(dpy, mod) : 0;
    const KeyCode keyKc = XKeysymToKeycode(dpy, key);
    for (int i = 0; i < repeat; ++i) {
        if (modKc) XTestFakeKeyEvent(dpy, modKc, True, CurrentTime);
        XTestFakeKeyEvent(dpy, keyKc, True,  CurrentTime);
        XTestFakeKeyEvent(dpy, keyKc, False, CurrentTime);
        if (modKc) XTestFakeKeyEvent(dpy, modKc, False, CurrentTime);
    }
    XFlush(dpy);
    return true;
}

// ── uinput fallback (ASCII / US layout, best-effort) ─────────
// Used only when there is no X display (e.g. pure Wayland without XWayland).
// uinput emits key *codes*, so it cannot produce arbitrary Unicode — only the
// ASCII subset below.  For full Unicode on Wayland, use clipboard-paste mode.
bool asciiToKey(QChar qc, int& code, bool& shift)
{
    static const int kLetter[26] = {
        KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J,
        KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T,
        KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z
    };
    const ushort u = qc.unicode();
    shift = false;
    if (u >= 'a' && u <= 'z') { code = kLetter[u - 'a']; return true; }
    if (u >= 'A' && u <= 'Z') { shift = true; code = kLetter[u - 'A']; return true; }
    if (u >= '1' && u <= '9') { code = KEY_1 + (u - '1'); return true; }
    if (u == '0')             { code = KEY_0; return true; }
    switch (u) {
        case ' ':  code = KEY_SPACE; return true;
        case '.':  code = KEY_DOT;   return true;
        case ',':  code = KEY_COMMA; return true;
        case '\n': case '\r': code = KEY_ENTER; return true;
        case '\t': code = KEY_TAB;   return true;
        default:   return false;     // unmapped — skip
    }
}

// A virtual keyboard device, created at first use (and tried again at each call
// until it can be: /dev/uinput usually needs a udev rule or group membership).
// Kept for the injector's lifetime, so the device is announced once and the
// compositor is not handed a new keyboard for every utterance.
class UinputKeyboard
{
public:
    UinputKeyboard() = default;
    UinputKeyboard(const UinputKeyboard&) = delete;
    UinputKeyboard& operator=(const UinputKeyboard&) = delete;
    ~UinputKeyboard() { close(); }

    // Whether the device is open, opening it if it is not yet.
    bool ready() { return m_fd >= 0 || open(); }

    void tap(int code, bool shift)
    {
        if (shift) { writeEvent(EV_KEY, KEY_LEFTSHIFT, 1); syn(); }
        writeEvent(EV_KEY, code, 1); syn();
        writeEvent(EV_KEY, code, 0); syn();
        if (shift) { writeEvent(EV_KEY, KEY_LEFTSHIFT, 0); syn(); }
    }
    void tapWithCtrl(int code)
    {
        writeEvent(EV_KEY, KEY_LEFTCTRL, 1); syn();
        writeEvent(EV_KEY, code, 1); syn();
        writeEvent(EV_KEY, code, 0); syn();
        writeEvent(EV_KEY, KEY_LEFTCTRL, 0); syn();
    }

private:
    bool open()
    {
        m_fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK);
        if (m_fd < 0) {
            if (!m_reportedOpenFailure) {
                m_reportedOpenFailure = true;
                qCWarning(lcInject, "cannot open /dev/uinput (%s): nothing will be "
                          "typed (see BUILD.md)", std::strerror(errno));
            }
            return false;
        }
        ioctl(m_fd, UI_SET_EVBIT, EV_KEY);
        ioctl(m_fd, UI_SET_EVBIT, EV_SYN);
        for (int k = 1; k < 128; ++k)        // enable the whole low keycode range
            ioctl(m_fd, UI_SET_KEYBIT, k);

        struct uinput_setup us;
        std::memset(&us, 0, sizeof(us));
        us.id.bustype = BUS_USB;
        us.id.vendor  = 0x1234;
        us.id.product = 0x5678;
        std::strncpy(us.name, "TrackType virtual keyboard", sizeof(us.name) - 1);
        if (ioctl(m_fd, UI_DEV_SETUP, &us) < 0 || ioctl(m_fd, UI_DEV_CREATE) < 0) {
            if (!m_reportedOpenFailure) {
                m_reportedOpenFailure = true;
                qCWarning(lcInject, "cannot create the uinput keyboard (%s): nothing "
                          "will be typed", std::strerror(errno));
            }
            ::close(m_fd);
            m_fd = -1;
            return false;
        }
        usleep(50000);   // give udev time to create the device node
        return true;
    }

    void close()
    {
        if (m_fd >= 0) { ioctl(m_fd, UI_DEV_DESTROY); ::close(m_fd); m_fd = -1; }
    }

    // NB: not named emit() — that is a Qt keyword macro (expands to nothing).
    void writeEvent(int type, int code, int val)
    {
        struct input_event ev;
        std::memset(&ev, 0, sizeof(ev));
        ev.type = type; ev.code = code; ev.value = val;
        const ssize_t r = ::write(m_fd, &ev, sizeof(ev));
        (void)r;
    }
    void syn() { writeEvent(EV_SYN, SYN_REPORT, 0); }

    int  m_fd = -1;
    bool m_reportedOpenFailure = false;   // logged once: open() is retried at each call
};

// One X connection, and the uinput device when there is no X display; each
// opened at its first use.
class LinuxKeyboard final : public KeyboardOutput
{
public:
    LinuxKeyboard();

    Result check() override;
    void requestPermission() override;
    Result typeUnicode(const QString& text) override;
    Result pressPaste() override;
    Result tap(Key key, int count) override;

private:
    // Whether to type through the portal: not once the user has refused.
    bool usePortal() const
    {
        return m_portal && m_portal->state() != Portal::Keyboard::State::Refused;
    }
    bool portalReady() const { return m_portal->state() == Portal::Keyboard::State::Ready; }

    std::unique_ptr<Portal::Keyboard> m_portal;   // null where there is none
    X11Keyboard    m_x11;
    UinputKeyboard m_uinput;   // opened only when there is no X display
};

} // namespace

std::unique_ptr<KeyboardOutput> KeyboardOutput::system()
{
    return std::make_unique<LinuxKeyboard>();
}

LinuxKeyboard::LinuxKeyboard()
{
    if (!Portal::isWaylandSession() || !Portal::Keyboard::available())
        return;
    // Lets the desktop allow it again without asking; of no use to anyone else.
    const QString key = QStringLiteral("inject/portalToken");
    const QString token = AppSettings::openStore()->value(key).toString();
    m_portal = std::make_unique<Portal::Keyboard>(token);
    QObject::connect(m_portal.get(), &Portal::Keyboard::tokenChanged, m_portal.get(),
                     [key](const QString& changed){
        AppSettings::openStore()->setValue(key, changed);
    });
    // Allowed before: have it ready for the first dictation.
    if (!token.isEmpty())
        m_portal->request();
}

void LinuxKeyboard::requestPermission()
{
    if (m_portal)
        m_portal->request();
}

KeyboardOutput::Result LinuxKeyboard::check()
{
    if (usePortal())
        return portalReady() ? Result::Ok : Result::AwaitingUser;
    return m_x11.available() || m_uinput.ready() ? Result::Ok : Result::NoKeyboard;
}

KeyboardOutput::Result LinuxKeyboard::typeUnicode(const QString& text)
{
    if (usePortal()) {
        if (!portalReady())
            return Result::AwaitingUser;
        const auto ucs4 = text.toUcs4();
        for (uint cp : ucs4)
            m_portal->tap(int(keysymForCodepoint(cp)));
        return Result::Ok;
    }
    if (m_x11.type(text))
        return Result::Ok;   // X11 / XWayland path (full Unicode)

    // Fallback: uinput can only synthesize the ASCII subset (layout-dependent).
    if (!m_uinput.ready())
        return Result::NoKeyboard;
    for (const QChar qc : text) {
        int code; bool shift;
        if (asciiToKey(qc, code, shift))
            m_uinput.tap(code, shift);
    }
    return Result::Ok;
}

KeyboardOutput::Result LinuxKeyboard::tap(Key key, int count)
{
    const bool backspace = (key == Key::Backspace);
    if (usePortal()) {
        if (!portalReady())
            return Result::AwaitingUser;
        for (int i = 0; i < count; ++i)
            m_portal->tap(backspace ? XK_BackSpace : XK_Left);
        return Result::Ok;
    }
    if (m_x11.chord(0, backspace ? XK_BackSpace : XK_Left, count))
        return Result::Ok;
    if (!m_uinput.ready())
        return Result::NoKeyboard;
    for (int i = 0; i < count; ++i)
        m_uinput.tap(backspace ? KEY_BACKSPACE : KEY_LEFT, false);
    return Result::Ok;
}

KeyboardOutput::Result LinuxKeyboard::pressPaste()
{
    if (usePortal()) {
        if (!portalReady())
            return Result::AwaitingUser;
        m_portal->tap(XK_v, XK_Control_L);
        return Result::Ok;
    }
    if (m_x11.chord(XK_Control_L, XK_v, 1))
        return Result::Ok;
    if (!m_uinput.ready())
        return Result::NoKeyboard;
    m_uinput.tapWithCtrl(KEY_V);
    return Result::Ok;
}
