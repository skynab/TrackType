#pragma once

#include <QString>
#include <memory>

#include "textsink.h"

class ClipboardPaste;

// Cross-platform Unicode text injector.  Types text into whatever window
// currently holds keyboard focus — the output stage of the dictation pipeline
// (DictationController's TextSink).
//
// Two injection modes:
//   Type           — synthesize per-character keystrokes (layout-independent
//                     Unicode): Windows SendInput KEYEVENTF_UNICODE, macOS
//                     CGEventKeyboardSetUnicodeString, Linux X11 XTest (uinput
//                     ASCII fallback when there is no X display).
//   ClipboardPaste — put the text on the clipboard and synthesize Ctrl/Cmd+V,
//                    then put the user's clipboard back (ClipboardPaste).
//                    For apps/platforms where per-character injection is
//                    unreliable (e.g. native Wayland, some Electron apps).
//
// Needs a QGuiApplication (for the clipboard) while in use.
class TextInjector final : public TextSink
{
public:
    TextInjector();
    ~TextInjector() override;   // gives back the clipboard if a paste just happened

    void setInjectionMode(InjectionMode mode) override { m_mode = mode; }
    InjectionMode injectionMode() const                { return m_mode; }

    // Inject `text` into the focused window using the current mode.  Accepts
    // arbitrary Unicode (including non-BMP).  No-op on unsupported platforms.
    void typeText(const QString& text) override;

    // Synthesize `count` Backspace key presses (used to retract live partials).
    void sendBackspaces(int count) override;

    // Synthesize `count` Left-arrow key presses (used for caret placement, e.g.
    // positioning between command-inserted brackets).
    void moveCursorLeft(int count) override;

private:
    // The keys sendBackspaces() and moveCursorLeft() press.
    enum class Key { Backspace, LeftArrow };

    // Per platform (textinjector_<os>): the three primitives everything above
    // is built on.
    void injectUnicode(const QString& text);  // per-character (Type mode)
    void sendPasteShortcut();                 // Ctrl/Cmd+V (paste mode)
    void tapKey(Key key, int count);          // press + release, `count` times (> 0)

    // Per platform: what the primitives keep open between calls (on Linux the
    // X connection and the uinput device; nothing on Windows or macOS).  Defined
    // per platform, and so is its deleter (Backend is incomplete here).
    struct Backend;
    struct BackendDeleter { void operator()(Backend* backend) const; };

    InjectionMode m_mode = InjectionMode::Type;
    std::unique_ptr<Backend, BackendDeleter> m_backend;  // created at first use
    std::unique_ptr<ClipboardPaste> m_clipboard;         // created at the first paste
};
