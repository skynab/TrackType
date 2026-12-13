#include "wer.h"

#include <algorithm>
#include <vector>

namespace Wer {

QStringList normalizeWords(const QString& text)
{
    const QString folded = text.normalized(QString::NormalizationForm_KC).toLower();

    QString cleaned;
    cleaned.reserve(folded.size() + folded.size() / 4);
    QChar prev;
    for (QChar c : folded) {
        if (c == QChar(0x2019) || c == QChar(0x2018) || c == QChar(0x02BC))
            c = QLatin1Char('\'');          // curly / modifier apostrophes
        // Marks are kept so scripts with combining vowel signs (Hindi, Bengali…)
        // stay intact when the eval is run in another language.
        if (c.isLetterOrNumber() || c.isMark() || c == QLatin1Char('\'')) {
            // Split digits from letters so "3pm" and "3 pm" compare equal.
            if ((prev.isDigit() && c.isLetter()) || (prev.isLetter() && c.isDigit()))
                cleaned += QLatin1Char(' ');
            cleaned += c;
        } else {
            cleaned += QLatin1Char(' ');
        }
        prev = c;
    }

    QStringList words;
    const QStringList parts = cleaned.split(QLatin1Char(' '));
    for (QString w : parts) {
        // Apostrophes only count inside a word: quotes and plural possessives drop.
        while (w.startsWith(QLatin1Char('\'')))
            w.remove(0, 1);
        while (w.endsWith(QLatin1Char('\'')))
            w.chop(1);
        if (!w.isEmpty())
            words << w;
    }
    return words;
}

double Score::rate() const
{
    if (referenceWords > 0)
        return double(errors()) / referenceWords;
    return errors() > 0 ? 1.0 : 0.0;
}

Score& Score::operator+=(const Score& other)
{
    referenceWords += other.referenceWords;
    substitutions  += other.substitutions;
    deletions      += other.deletions;
    insertions     += other.insertions;
    return *this;
}

Alignment align(const QString& reference, const QString& hypothesis)
{
    const QStringList ref = normalizeWords(reference);
    const QStringList hyp = normalizeWords(hypothesis);
    const int n = int(ref.size());
    const int m = int(hyp.size());

    // A compound written as one word on one side and two on the other
    // ("offsite" / "off-site", "Lakeview" / "Lake View") is spacing, not a
    // recognition error, so it aligns at no cost.
    auto split = [&](int i, int j) {   // ref[i-1] == hyp[j-2] + hyp[j-1]
        return i >= 1 && j >= 2 && ref[i - 1] == hyp[j - 2] + hyp[j - 1];
    };
    auto join = [&](int i, int j) {    // ref[i-2] + ref[i-1] == hyp[j-1]
        return i >= 2 && j >= 1 && ref[i - 2] + ref[i - 1] == hyp[j - 1];
    };

    // d(i, j): minimum edits turning ref[0..i) into hyp[0..j).
    std::vector<int> table(size_t(n + 1) * size_t(m + 1));
    auto d = [&](int i, int j) -> int& { return table[size_t(i) * size_t(m + 1) + size_t(j)]; };
    for (int i = 0; i <= n; ++i) d(i, 0) = i;
    for (int j = 0; j <= m; ++j) d(0, j) = j;
    for (int i = 1; i <= n; ++i) {
        for (int j = 1; j <= m; ++j) {
            const int diag = d(i - 1, j - 1) + (ref[i - 1] == hyp[j - 1] ? 0 : 1);
            int best = std::min({ diag, d(i - 1, j) + 1, d(i, j - 1) + 1 });
            if (split(i, j)) best = std::min(best, d(i - 1, j - 2));
            if (join(i, j))  best = std::min(best, d(i - 2, j - 1));
            d(i, j) = best;
        }
    }

    // Walk back from the end to recover one optimal alignment.
    Alignment a;
    a.score.referenceWords = n;
    QStringList ops;   // collected back to front
    int i = n, j = m;
    while (i > 0 || j > 0) {
        if (i > 0 && j > 0
            && d(i, j) == d(i - 1, j - 1) + (ref[i - 1] == hyp[j - 1] ? 0 : 1)) {
            if (ref[i - 1] == hyp[j - 1]) {
                ops << ref[i - 1];
            } else {
                ++a.score.substitutions;
                ops << QStringLiteral("[%1->%2]").arg(ref[i - 1], hyp[j - 1]);
            }
            --i;
            --j;
        } else if (split(i, j) && d(i, j) == d(i - 1, j - 2)) {
            ops << ref[i - 1];
            --i;
            j -= 2;
        } else if (join(i, j) && d(i, j) == d(i - 2, j - 1)) {
            ops << ref[i - 1] << ref[i - 2];   // reversed below
            i -= 2;
            --j;
        } else if (i > 0 && d(i, j) == d(i - 1, j) + 1) {
            ++a.score.deletions;
            ops << QStringLiteral("[-%1]").arg(ref[i - 1]);
            --i;
        } else {
            ++a.score.insertions;
            ops << QStringLiteral("[+%1]").arg(hyp[j - 1]);
            --j;
        }
    }
    std::reverse(ops.begin(), ops.end());
    a.diff = ops.join(QLatin1Char(' '));
    return a;
}

} // namespace Wer
