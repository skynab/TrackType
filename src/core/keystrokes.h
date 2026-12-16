#pragma once

#include <QString>
#include <QStringList>

// ─────────────────────────────────────────────────────────────────────────────
//  Keystrokes — how typed text maps onto key presses in the focused window.
//
//  Backspace and Left-arrow move over one user-visible character (grapheme
//  cluster) at a time, not one QChar: an emoji is two UTF-16 code units, and
//  "e" + a combining accent is two code points, yet each is one press.  So the
//  number of presses that retract or step over text is count(), never size().
//
//  Pure logic on Qt Core, testable headless.
// ─────────────────────────────────────────────────────────────────────────────
namespace Keystrokes {

// Backspace (or Left-arrow) presses that cover `text`: its grapheme clusters.
int count(const QString& text);

// `text` cut into pieces of at most `maxUnits` UTF-16 code units, only between
// grapheme clusters, so no character is split across two key events.  A single
// cluster longer than `maxUnits` becomes a piece of its own.  Joined, the
// pieces are `text`.
QStringList chunks(const QString& text, int maxUnits);

} // namespace Keystrokes
