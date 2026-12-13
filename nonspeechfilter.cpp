#include "nonspeechfilter.h"

#include <QRegularExpression>

namespace NonSpeechFilter {

namespace {
// One caption: (…), […], *…*, a music-note-delimited span, or loose notes.
// U+266A/U+266B are ♪ and ♫.
const QString kCaption = QStringLiteral(
    R"((?:\([^()]*\)|\[[^\[\]]*\]|\*[^*\n]+\*|[\x{266A}\x{266B}][^\x{266A}\x{266B}]*[\x{266A}\x{266B}]|[\x{266A}\x{266B}]+))");
} // namespace

QString clean(const QString& text)
{
    static const QRegularExpression leading(QStringLiteral(R"(^\s*)") + kCaption);
    static const QRegularExpression trailing(kCaption + QStringLiteral(R"(\s*$)"));

    QString t = text.trimmed();
    for (;;) {   // "(laughs) (laughs) Fine." — strip until nothing changes
        const QString before = t;
        t.remove(leading);
        t.remove(trailing);
        t = t.trimmed();
        if (t == before)
            break;
    }

    for (const QChar c : t) {
        if (c.isLetterOrNumber())
            return t;
    }
    return {};   // only punctuation or symbols left, e.g. "??" or "..."
}

} // namespace NonSpeechFilter
