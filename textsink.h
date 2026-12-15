#pragma once

#include <QString>

// ─────────────────────────────────────────────────────────────────────────────
//  TextSink — where DictationController puts recognized text: the focused
//  window, in the app (SystemTextSink in textinjector.h), or a recorder in tests.
// ─────────────────────────────────────────────────────────────────────────────
class TextSink
{
public:
    virtual ~TextSink() = default;

    // Insert `text` at the caret.
    virtual void typeText(const QString& text) = 0;
    // Delete the `count` characters before the caret (Backspace).
    virtual void sendBackspaces(int count) = 0;
    // Move the caret `count` characters left.
    virtual void moveCursorLeft(int count) = 0;
};
