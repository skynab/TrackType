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
    enum class Mode { Type, ClipboardPaste };

    TextInjector();
    ~TextInjector() override;   // gives back the clipboard if a paste just happened

    void setMode(Mode mode) { m_mode = mode; }
    Mode mode() const       { return m_mode; }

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

    // Per platform: the three primitives everything above is built on.  They
    // keep no state (each call opens what it needs).
    static void injectUnicode(const QString& text);  // per-character (Type mode)
    static void sendPasteShortcut();                 // Ctrl/Cmd+V (paste mode)
    static void tapKey(Key key, int count);          // press + release, `count` times (> 0)

    Mode m_mode = Mode::Type;
    std::unique_ptr<ClipboardPaste> m_clipboard;     // created at the first paste
};
