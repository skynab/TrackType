#pragma once

#include <QString>
#include <QStringList>

// ─────────────────────────────────────────────────────────────────────────────
//  Word error rate (WER) scoring for the dictation eval.
//
//  WER = (substitutions + deletions + insertions) / reference word count, from a
//  minimum-edit-distance alignment of the two word sequences.  Both texts are
//  normalized first (see normalizeWords) so that capitalization and
//  punctuation, which TextNormalizer and the user's own style decide, do not
//  count as recognition errors.  For the same reason a compound written as one
//  word on one side and two on the other ("offsite" / "off-site") matches.
// ─────────────────────────────────────────────────────────────────────────────
namespace Wer {

// Lowercase, fold Unicode compatibility forms and curly apostrophes, treat every
// character other than a letter, digit or in-word apostrophe as a word break,
// break between digits and letters, and split.
// "Don't stop—it's 3.5km!" → {"don't", "stop", "it's", "3", "5", "km"}
QStringList normalizeWords(const QString& text);

struct Score
{
    int referenceWords = 0;
    int substitutions  = 0;   // a reference word recognized as a different word
    int deletions      = 0;   // a reference word missing from the hypothesis
    int insertions     = 0;   // an extra word in the hypothesis

    int errors() const { return substitutions + deletions + insertions; }

    // errors / referenceWords.  With an empty reference (e.g. a silence clip)
    // this is 0 for an empty hypothesis and 1 for any output at all.
    double rate() const;

    // Sum counts, for a corpus-level WER (total errors / total words), which
    // weights clips by length rather than averaging per-clip rates.
    Score& operator+=(const Score& other);
};

struct Alignment
{
    Score score;
    // Human-readable diff on the normalized words: matches are plain,
    // substitutions are "[ref->hyp]", deletions "[-ref]", insertions "[+hyp]".
    QString diff;
};

Alignment align(const QString& reference, const QString& hypothesis);

inline Score score(const QString& reference, const QString& hypothesis)
{
    return align(reference, hypothesis).score;
}

} // namespace Wer
