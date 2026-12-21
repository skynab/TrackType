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
//
//  Whatever types says whether it could: each call returns an empty string, or
//  why the keys did not reach the window (human-readable, for the UI), in which
//  case take it that nothing was typed or deleted.
// ─────────────────────────────────────────────────────────────────────────────
class TextSink
{
public:
    virtual ~TextSink() = default;

    // How typeText() inserts text.  Backspace and Left-arrow are keystrokes
    // either way.
    virtual void setInjectionMode(InjectionMode mode) = 0;

    // Why nothing can be typed at the moment (no permission, no keyboard to
    // press), as far as can be told without typing; empty when it can.
    [[nodiscard]] virtual QString typingProblem() = 0;

    // Dictation is about to start: typingProblem(), and if it is a permission
    // the OS can ask the user for, have it ask.
    [[nodiscard]] virtual QString prepare() = 0;

    // Insert `text` at the caret.
    [[nodiscard]] virtual QString typeText(const QString& text) = 0;
    // Press Backspace `count` times: deletes that many user-visible
    // characters before the caret (see Keystrokes::count).
    [[nodiscard]] virtual QString sendBackspaces(int count) = 0;
    // Press Left-arrow `count` times.
    [[nodiscard]] virtual QString moveCursorLeft(int count) = 0;
};
