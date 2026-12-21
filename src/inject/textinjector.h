#pragma once

#include <QString>
#include <memory>

#include "textsink.h"

class ClipboardPaste;

// ─────────────────────────────────────────────────────────────────────────────
//  KeyboardOutput — the keys this OS can press into the focused window: what
//  TextInjector is built on.  One per OS (textinjector_<os>), built into the
//  app; tests use a recorder.
//
//      Windows  SendInput, KEYEVENTF_UNICODE for text
//      macOS    CGEventKeyboardSetUnicodeString + CGEventPost (needs
//               Accessibility permission)
//      Linux    X11 XTest (X11Typing plans it); uinput, ASCII only, when there
//               is no X display
// ─────────────────────────────────────────────────────────────────────────────
class KeyboardOutput
{
public:
    enum class Key { Backspace, LeftArrow };

    virtual ~KeyboardOutput() = default;

    // Type `text` (any Unicode, non-BMP included), independent of the layout.
    virtual void typeUnicode(const QString& text) = 0;
    // Press Ctrl+V (Cmd+V on macOS).
    virtual void pressPaste() = 0;
    // Press and release `key` `count` times (count > 0).
    virtual void tap(Key key, int count) = 0;

    // This OS's.  Defined in textinjector_<os>, so only the app has it.
    static std::unique_ptr<KeyboardOutput> system();
};

// ─────────────────────────────────────────────────────────────────────────────
//  TextInjector — the TextSink of the app: types recognized text into
//  whatever window holds keyboard focus, through a KeyboardOutput.
//
//  Two injection modes:
//    Type           — each character as a key press (KeyboardOutput::typeUnicode).
//    ClipboardPaste — the text on the clipboard, then Ctrl/Cmd+V, then the
//                     user's clipboard put back (ClipboardPaste).  For apps
//                     where per-character typing is unreliable (e.g. native
//                     Wayland, some Electron apps).
//  Backspace and Left arrow are key presses in either mode.
//
//  Needs a QGuiApplication (for the clipboard) while in use.
// ─────────────────────────────────────────────────────────────────────────────
class TextInjector final : public TextSink
{
public:
    explicit TextInjector(std::unique_ptr<KeyboardOutput> keyboard);
    ~TextInjector() override;   // gives back the clipboard if a paste just happened

    void setInjectionMode(InjectionMode mode) override { m_mode = mode; }
    InjectionMode injectionMode() const                { return m_mode; }

    // Insert `text` at the caret, the current mode's way.
    void typeText(const QString& text) override;
    // Press Backspace `count` times (retracting live partials, undo).
    void sendBackspaces(int count) override;
    // Press Left arrow `count` times (the caret inside command output, e.g.
    // between brackets).
    void moveCursorLeft(int count) override;

private:
    InjectionMode m_mode = InjectionMode::Type;
    std::unique_ptr<KeyboardOutput> m_keyboard;
    std::unique_ptr<ClipboardPaste> m_clipboard;   // created at the first paste
};
