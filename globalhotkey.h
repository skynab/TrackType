#pragma once

#include <QObject>
#include <QKeySequence>
#include <memory>

// System-wide hotkey: emits pressed()/released() for a key combination no matter
// which window has focus.
//   Windows — RegisterHotKey (press only; released() fires right after pressed(),
//             so push-to-talk degrades to toggle on Windows).
//   macOS   — Carbon RegisterEventHotKey (true press + release).
//   Linux   — X11 XGrabKey on a dedicated connection/thread (press + release;
//             X11 / XWayland only — pure Wayland has no global-hotkey API).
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
    // clears it.  Returns true on success.
    bool setShortcut(const QKeySequence& seq);
    QKeySequence shortcut() const { return m_seq; }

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

    QKeySequence m_seq;
    NativePtr    m_native;
};
