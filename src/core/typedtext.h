#pragma once

#include <QString>

class TextSink;

// ─────────────────────────────────────────────────────────────────────────────
//  TypedText — what dictation has typed into the focused window and may still
//  take back, and the only code that types there or takes it back:
//
//      ...the user's text | last committed text | live partial | caret
//
//  The live partial is replaced by the next one or by the final; the committed
//  text before it can be undone.  Both are kept in one place because Backspace
//  only deletes at the caret: undoing the one means deleting the other first.
//
//  At most one partial is on screen at a time, whichever session it is from.
//  Lengths are Backspace presses (Keystrokes::count), not QChars.  Each call
//  that types returns an empty string, or why it could not (TextSink).
// ─────────────────────────────────────────────────────────────────────────────
class TypedText
{
public:
    // `sink` is borrowed and must outlive this.
    explicit TypedText(TextSink* sink) : m_sink(sink) {}

    // Whether undo() has committed text to delete.
    bool canUndo() const { return m_committed > 0; }

    // Type `text` as the live partial, in place of the previous one.
    QString showPartial(const QString& text);

    // The utterance is final: delete its live partial, then type `text` and
    // press Left-arrow `cursorBack` times.  Empty `text` types nothing, and
    // what was committed before can still be undone.  Text with the caret moved
    // back into it cannot be undone (Backspace would delete the wrong part).
    // After a failure what is before the caret is unknown, so nothing can be.
    QString commit(const QString& text, int cursorBack);

    // Delete the last committed text, once.  A live partial after it goes too;
    // its utterance is typed again by the next partial or the final.
    QString undo();

    // The live partial, if any, stays on screen for good: its utterance will
    // get no final.
    void forgetPartial() { m_partial = 0; }

private:
    TextSink* m_sink;
    int       m_partial   = 0;   // the live partial on screen
    int       m_committed = 0;   // the last committed text, just before it
};
