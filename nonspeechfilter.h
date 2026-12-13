#pragma once

#include <QString>

// ─────────────────────────────────────────────────────────────────────────────
//  NonSpeechFilter — removes what whisper writes for sounds that are not words.
//
//  Whisper learned from subtitles, so it captions noises: in the dictation eval
//  typing came out as "(clapping)", a door as "(gunshot)", a hum as "(machine
//  whirring)", music as "(eerie music)".  In dictation those would be typed
//  into the user's document.
//
//  Captions — (…), […], *…* and ♪…♪ — are removed from the start and end of the
//  text, and text left without a letter or digit is dropped, so "(coughs) So
//  the plan is ready." keeps its words.  A caption in the middle of a sentence
//  is kept: there it is more likely a real parenthesis.
//
//  Whisper's own guard did not help: its no-speech probability was 0 for every
//  clip, and suppressing caption tokens (suppress_nst) made it write "you" or
//  "??" instead, which are harder to tell from real words.
//
//  Pure text logic, testable headless.
// ─────────────────────────────────────────────────────────────────────────────
namespace NonSpeechFilter {

// The text with leading/trailing captions removed, or empty if nothing that
// could be speech is left.
QString clean(const QString& text);

} // namespace NonSpeechFilter
