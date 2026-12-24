#pragma once

#include <QString>

// Formats a stream of recognized speech segments for injection:
//   * inserts a single space between consecutive segments (but not before the
//     very first one, nor next to Chinese or Japanese text, which has none),
//   * capitalizes the first letter of the document and of any segment that
//     follows sentence-ending punctuation (. ! ? and their full-width forms),
//   * fits the output of a voice command in between: "hello", ".", "next"
//     becomes "Hello. Next".
//
// Pure logic, no platform/GUI dependencies, so it is unit-testable without a
// real focused window.  When disabled it passes segments through unchanged
// (preserving whatever spacing the recognizer produced).
class TextNormalizer
{
public:
    void setEnabled(bool enabled) { m_enabled = enabled; }
    bool isEnabled() const        { return m_enabled; }

    // Forget all state (call when starting a fresh dictation session).
    void reset();

    // Normalize a finalized segment and advance internal state.  Returns the
    // exact text that should be injected (may be empty for blank input).
    QString normalize(const QString& rawSegment);

    // Space the output of a voice command and advance internal state.  The
    // text itself is the user's and is never changed, only given a leading
    // space where it needs one: a word or "[" does, "." or a line break does
    // not.  `caret` is where in `text` the caret is left, -1 for its end; what
    // is dictated next goes there, with no space before it.
    QString insertCommand(const QString& text, int caret = -1);

    // Format a live (in-progress) segment the way normalize() would, WITHOUT
    // advancing state — for previewing partial results.
    QString previewPartial(const QString& rawSegment) const;

private:
    bool    needsSpaceBefore(const QString& text) const;
    QString format(const QString& seg) const;

    bool m_enabled = true;
    bool m_joinNext = true;    // no space before the next text (nothing emitted
                               // yet, or after a line break, "(", "-", …)
    bool m_afterCjk = false;   // the last text ended in Chinese or Japanese
    bool m_capNext = true;     // capitalize the next segment's first letter
};
