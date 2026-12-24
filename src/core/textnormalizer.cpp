#include "textnormalizer.h"

#include <algorithm>

namespace {
// True if the last non-space character of `s` ends a sentence.
bool endsSentence(const QString& s)
{
    static const QString enders = QStringLiteral(".!?\u3002\uFF01\uFF1F\uFF0E");
    for (qsizetype i = s.size() - 1; i >= 0; --i) {
        const QChar c = s.at(i);
        if (!c.isSpace())
            return enders.contains(c);
    }
    return false;
}

// Whether `c` is written without spaces around it: Chinese characters,
// Japanese kana, and the punctuation of both.  (Korean does use spaces.)
bool isCjk(char32_t c)
{
    if ((c >= 0x3000 && c <= 0x30FF) || (c >= 0xFF00 && c <= 0xFF9F))
        return true;   // CJK punctuation and kana; full- and half-width forms
    const QChar::Script script = QChar::script(c);
    return script == QChar::Script_Han || script == QChar::Script_Hiragana
        || script == QChar::Script_Katakana || script == QChar::Script_Bopomofo;
}

bool startsCjk(const QString& s)
{
    if (s.size() > 1 && s.at(0).isHighSurrogate())
        return isCjk(QChar::surrogateToUcs4(s.at(0), s.at(1)));
    return !s.isEmpty() && isCjk(s.at(0).unicode());
}

bool endsCjk(const QString& s)
{
    const auto n = s.size();
    if (n > 1 && s.at(n - 1).isLowSurrogate())
        return isCjk(QChar::surrogateToUcs4(s.at(n - 2), s.at(n - 1)));
    return n > 0 && isCjk(s.at(n - 1).unicode());
}

// A command that is just one of these joins the words on both sides of it.
// (Straight quotes may open or close: with no way to tell, add no space.)
bool isJoiner(const QString& s)
{
    static const QString joiners = QStringLiteral("-/\\@_'\"\u2013\u2014");
    return s.size() == 1 && joiners.contains(s.at(0));
}

// Whether a command's output goes right after the word before it.
bool attachesToPrevious(const QString& s)
{
    static const QString closers = QStringLiteral(".,!?)]}%\u2026\u2019\u201D\u00BB");
    const QChar c = s.at(0);
    if (c == ':' || c == ';')
        return s.size() == 1 || s.at(1).isSpace();   // not a ":)"
    return c.isSpace() || closers.contains(c) || isJoiner(s);
}

// Whether what is dictated after a command's output goes right after it.
bool attachesToNext(const QString& s)
{
    static const QString openers = QStringLiteral("([{\u2018\u201C\u00AB");
    const QChar c = s.at(s.size() - 1);
    return c.isSpace() || openers.contains(c) || isJoiner(s);
}

// Whether `s` leaves the sentence under way, so that no capital follows.
// Other symbols (a bracket, an emoji) leave that as it was.
bool continuesSentence(const QString& s)
{
    const QString t = s.trimmed();
    if (t.isEmpty())
        return false;
    if (QStringLiteral(",;:").contains(t.at(t.size() - 1)))
        return true;
    if (isJoiner(t) && t != QLatin1String("\"") && t != QLatin1String("'"))
        return true;
    return std::any_of(t.begin(), t.end(), [](QChar c){ return c.isLetterOrNumber(); });
}
} // namespace

void TextNormalizer::reset()
{
    m_joinNext = true;
    m_afterCjk = false;
    m_capNext  = true;
}

bool TextNormalizer::needsSpaceBefore(const QString& text) const
{
    return !m_joinNext && !m_afterCjk && !startsCjk(text);
}

QString TextNormalizer::format(const QString& seg) const
{
    QString s = seg;
    if (m_capNext && !s.isEmpty())
        s[0] = s.at(0).toUpper();
    return needsSpaceBefore(seg) ? QLatin1Char(' ') + s : s;
}

QString TextNormalizer::normalize(const QString& rawSegment)
{
    if (!m_enabled) {
        // Pass-through: keep the recognizer's own text/spacing.
        if (!rawSegment.isEmpty())
            m_joinNext = false;
        return rawSegment;
    }

    const QString seg = rawSegment.trimmed();
    if (seg.isEmpty())
        return {};

    const QString out = format(seg);
    m_joinNext = false;
    m_afterCjk = endsCjk(seg);
    m_capNext  = endsSentence(seg);
    return out;
}

QString TextNormalizer::insertCommand(const QString& text, int caret)
{
    if (text.isEmpty())
        return {};   // types nothing, so changes nothing

    const bool space = m_enabled && needsSpaceBefore(text) && !attachesToPrevious(text);

    // What the next text follows.
    const QString before = caret < 0 ? text : text.left(caret);
    m_joinNext = caret >= 0 || attachesToNext(before);
    m_afterCjk = endsCjk(before);
    if (endsSentence(before) || before.endsWith(QLatin1Char('\n')))
        m_capNext = true;
    else if (continuesSentence(before))
        m_capNext = false;

    return space ? QLatin1Char(' ') + text : text;
}

QString TextNormalizer::previewPartial(const QString& rawSegment) const
{
    if (!m_enabled)
        return rawSegment;

    const QString seg = rawSegment.trimmed();
    if (seg.isEmpty())
        return {};
    return format(seg);
}
