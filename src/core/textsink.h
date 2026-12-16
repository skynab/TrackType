#pragma once

#include <QString>

// How recognized text reaches the focused window.
enum class InjectionMode {
    Type,             // synthesized keystrokes, one per character
    ClipboardPaste,   // put on the clipboard, then Ctrl/Cmd+V
};

// ─────────────────────────────────────────────────────────────────────────────
//  TextSink — where DictationController puts recognized text: the focused
//  window, in the app (TextInjector), or a recorder in tests.
// ─────────────────────────────────────────────────────────────────────────────
class TextSink
{
public:
    virtual ~TextSink() = default;

    // How typeText() inserts text.  Backspace and Left-arrow are keystrokes
    // either way.
    virtual void setInjectionMode(InjectionMode mode) = 0;

    // Insert `text` at the caret.
    virtual void typeText(const QString& text) = 0;
    // Press Backspace `count` times: deletes that many user-visible
    // characters before the caret (see Keystrokes::count).
    virtual void sendBackspaces(int count) = 0;
    // Press Left-arrow `count` times.
    virtual void moveCursorLeft(int count) = 0;
};
