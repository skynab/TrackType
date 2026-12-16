#pragma once

#include <QString>

// ─────────────────────────────────────────────────────────────────────────────
//  TextSink — where DictationController puts recognized text: the focused
//  window, in the app (TextInjector), or a recorder in tests.
// ─────────────────────────────────────────────────────────────────────────────
class TextSink
{
public:
    virtual ~TextSink() = default;

    // Insert `text` at the caret.
    virtual void typeText(const QString& text) = 0;
    // Press Backspace `count` times: deletes that many user-visible
    // characters before the caret (see Keystrokes::count).
    virtual void sendBackspaces(int count) = 0;
    // Press Left-arrow `count` times.
    virtual void moveCursorLeft(int count) = 0;
};
