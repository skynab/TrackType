#pragma once

#include <QCoreApplication>   // Q_DECLARE_TR_FUNCTIONS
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
//      Linux    Wayland sessions: the desktop's RemoteDesktop portal, where it
//               has one and the user allows it.  Otherwise X11 XTest (X11Typing plans it); uinput, ASCII only, when there
//               is no X display
// ─────────────────────────────────────────────────────────────────────────────
class KeyboardOutput
{
public:
    enum class Key { Backspace, LeftArrow };

    // Whether the keys were pressed.  Anything but Ok: take it that none were.
    enum class Result {
        Ok,
        NoPermission,   // macOS: Accessibility permission is not granted
        AwaitingUser,   // Wayland: the desktop has yet to ask the user, or is asking
        NoKeyboard,     // Linux: neither an X display nor /dev/uinput
        Refused,        // the OS did not take the key events
    };

    virtual ~KeyboardOutput() = default;

    // Whether keys could be pressed now, as far as can be told without pressing
    // any.
    virtual Result check() = 0;

    // Have the OS ask the user for the permission check() says is missing,
    // where it has a way to.  Returns at once: the answer comes later, if ever.
    virtual void requestPermission() {}

    // Type `text` (any Unicode, non-BMP included), independent of the layout.
    virtual Result typeUnicode(const QString& text) = 0;
    // Press Ctrl+V (Cmd+V on macOS).
    virtual Result pressPaste() = 0;
    // Press and release `key` `count` times (count > 0).
    virtual Result tap(Key key, int count) = 0;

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
    Q_DECLARE_TR_FUNCTIONS(TextInjector)
public:
    explicit TextInjector(std::unique_ptr<KeyboardOutput> keyboard);
    ~TextInjector() override;   // gives back the clipboard if a paste just happened

    void setInjectionMode(InjectionMode mode) override { m_mode = mode; }
    InjectionMode injectionMode() const                { return m_mode; }

    // Each returns an empty string, or why it failed (TextSink).
    QString typingProblem() override;
    QString prepare() override;
    // Insert `text` at the caret, the current mode's way.
    QString typeText(const QString& text) override;
    // Press Backspace `count` times (retracting live partials, undo).
    QString sendBackspaces(int count) override;
    // Press Left arrow `count` times (the caret inside command output, e.g.
    // between brackets).
    QString moveCursorLeft(int count) override;

private:
    // What to tell the user about `result`; empty for Ok.
    static QString explain(KeyboardOutput::Result result);

    InjectionMode m_mode = InjectionMode::Type;
    std::unique_ptr<KeyboardOutput> m_keyboard;
    std::unique_ptr<ClipboardPaste> m_clipboard;   // created at the first paste
};
