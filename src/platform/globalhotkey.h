#pragma once

#include <QObject>
#include <QKeySequence>
#include <memory>

// System-wide hotkey: emits pressed()/released() for a key combination no matter
// which window has focus.
//   Windows — RegisterHotKey for the press; the release is seen by checking
//             the key (GetAsyncKeyState) every 20 ms while it is held.
//   macOS   — Carbon RegisterEventHotKey (true press + release).
//   Linux   — X11 XGrabKey on a dedicated connection/thread (press + release);
//             in a Wayland session the desktop's GlobalShortcuts portal, where
//             it has one: the desktop asks the user, who may pick another key.
//
// Keys: letters, digits, punctuation, F-keys, Space, Tab, Return, Escape,
// Backspace, Delete, the arrows and Home / End / Page Up / Page Down, with any
// of Ctrl, Alt, Shift and Meta.  On macOS Qt names the modifiers after their
// role, so Ctrl is ⌘ (Command) and Meta is ⌃ (Control), as Settings shows them.
//
// globalhotkey.cpp holds the shared part; each platform's registration is in
// globalhotkey_win.cpp / globalhotkey_mac.mm / globalhotkey_linux.cpp, and CMake
// compiles the one for the target platform.
class GlobalHotkey : public QObject
{
    Q_OBJECT
public:
    explicit GlobalHotkey(QObject* parent = nullptr);
    ~GlobalHotkey() override;

    // Register `seq` (its first chord) as the global hotkey; an empty sequence
    // clears it.  Returns false if the key cannot be mapped (supportsKey()) or
    // the OS refuses it (another app holds it; on Linux, no X display), and
    // then no hotkey is registered.  On Wayland a refusal comes too late for
    // that, and is only logged.
    bool setShortcut(const QKeySequence& seq);
    QKeySequence shortcut() const { return m_seq; }

    // Whether `seq`'s first chord has a key this platform can register at all.
    // An empty sequence is supported (it clears the hotkey).
    static bool supportsKey(const QKeySequence& seq);

signals:
    void pressed();
    void released();

private:
    // One registered hotkey, per platform.  It registers in its constructor and
    // unregisters in its destructor; it emits pressed()/released() on the owner,
    // on the owner's thread.  Defined per platform, and so is its deleter
    // (Native is incomplete here).
    struct Native;
    struct NativeDeleter { void operator()(Native* native) const; };
    using NativePtr = std::unique_ptr<Native, NativeDeleter>;

    // Per platform: the registration for `qtKey` + `qtModifiers`, or nullptr if
    // the key cannot be mapped or the OS refuses it.
    NativePtr registerNative(int qtKey, int qtModifiers);
    // Per platform: whether `qtKey` (without modifiers) maps to a native key.
    static bool mapsKey(int qtKey);

    QKeySequence m_seq;
    NativePtr    m_native;
};
