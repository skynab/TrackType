#include "transcriptprocessor.h"

#include "keystrokes.h"

#include <QList>
#include <QStringList>

const QString TranscriptProcessor::CursorMark = QStringLiteral("{|}");

namespace {
// Marks the recognizer adds around what it takes for a sentence or a pause.
bool isMark(QChar c)
{
    static const QString marks = QStringLiteral(".,!?;:\u3002\uFF0C\u3001\uFF01\uFF1F\uFF1B\uFF1A\u2026");
    return marks.contains(c);
}

void chopMarks(QString& s)
{
    while (!s.isEmpty() && (isMark(s.back()) || s.back().isSpace()))
        s.chop(1);
}

// A word of the transcript, lower-case, apart from the marks around it.
struct Word
{
    QString   text;
    qsizetype start = 0, end = 0;   // in the transcript, marks included
    bool      markBefore = false, markAfter = false;
};

QList<Word> splitWords(const QString& s)
{
    QList<Word> words;
    qsizetype i = 0;
    while (i < s.size()) {
        while (i < s.size() && s.at(i).isSpace())
            ++i;
        if (i == s.size())
            break;
        Word w;
        w.start = i;
        while (i < s.size() && !s.at(i).isSpace())
            ++i;
        w.end = i;
        qsizetype from = w.start, to = w.end;
        while (from < to && isMark(s.at(from)))
            ++from;
        while (to > from && isMark(s.at(to - 1)))
            --to;
        w.markBefore = from > w.start;
        w.markAfter  = to < w.end;
        w.text       = s.mid(from, to - from).toLower();
        words << w;
    }
    return words;
}

// Whether `phrase` is said at words[at...], with no mark inside it.
bool saidAt(const QList<Word>& words, qsizetype at, const QStringList& phrase)
{
    if (phrase.isEmpty() || at + phrase.size() > words.size())
        return false;
    for (qsizetype i = 0; i < phrase.size(); ++i) {
        const Word& w = words.at(at + i);
        if (w.text != phrase.at(i) || (i > 0 && w.markBefore)
            || (i + 1 < phrase.size() && w.markAfter))
            return false;
    }
    return true;
}
} // namespace

TranscriptProcessor::TranscriptProcessor()
    : m_commands(defaultCommands())
{
}

void TranscriptProcessor::reset()
{
    m_normalizer.reset();
    m_dictatedEnd = QChar();
}

// Changing these?  Lists saved by earlier versions follow only if appsettings.cpp
// knows them as built-in (AppSettings::load).
QMap<QString, QString> TranscriptProcessor::defaultCommands()
{
    // Pairs come with the caret placed between them.
    return {
        {QStringLiteral("new line"),          QStringLiteral("\n")},
        {QStringLiteral("new paragraph"),     QStringLiteral("\n\n")},
        {QStringLiteral("period"),            QStringLiteral(".")},
        {QStringLiteral("full stop"),         QStringLiteral(".")},
        {QStringLiteral("comma"),             QStringLiteral(",")},
        {QStringLiteral("question mark"),     QStringLiteral("?")},
        {QStringLiteral("exclamation mark"),  QStringLiteral("!")},
        {QStringLiteral("exclamation point"), QStringLiteral("!")},
        {QStringLiteral("colon"),             QStringLiteral(":")},
        {QStringLiteral("semicolon"),         QStringLiteral(";")},
        {QStringLiteral("hyphen"),            QStringLiteral("-")},
        {QStringLiteral("brackets"),          QStringLiteral("[") + CursorMark + QStringLiteral("]")},
        {QStringLiteral("parentheses"),       QStringLiteral("(") + CursorMark + QStringLiteral(")")},
        {QStringLiteral("quotes"),            QStringLiteral("\"") + CursorMark + QStringLiteral("\"")},
    };
}

QString TranscriptProcessor::commandKey(const QString& raw)
{
    QString k = raw.trimmed().toLower();
    chopMarks(k);
    return k;
}

TranscriptProcessor::Result TranscriptProcessor::processFinal(const QString& rawTranscript)
{
    Output out;
    const auto it = m_commands.constFind(commandKey(rawTranscript));
    if (it != m_commands.constEnd())
        addCommand(it.value(), out);
    else if (m_inlineCommands && m_normalizer.isEnabled())
        addMixed(rawTranscript, out);
    else
        addDictation(rawTranscript, out);

    // Left-arrow presses over what follows the caret position.
    return Result{ out.before + out.after, Keystrokes::count(out.after) };
}

void TranscriptProcessor::addDictation(const QString& text, Output& out)
{
    const QString typed = m_normalizer.normalize(text);
    if (typed.isEmpty())
        return;
    out.before += typed;
    m_dictatedEnd = typed.back();
}

void TranscriptProcessor::addCommand(const QString& command, Output& out)
{
    QString text = command;
    const qsizetype mark = text.indexOf(CursorMark);
    if (mark >= 0)
        text.remove(mark, CursorMark.size());

    // The recognizer ends most utterances with a period of its own: "period"
    // said after that means the same one.  (Said again, it is typed.)
    const bool there = m_normalizer.isEnabled() && text.size() == 1
                    && isMark(text.front()) && text.front() == m_dictatedEnd;
    m_dictatedEnd = QChar();
    if (there)
        return;

    // Spaced to fit the text around it, which goes on after it, or at the
    // caret it leaves.
    const QString typed = m_normalizer.insertCommand(text, int(mark));
    if (mark < 0) {
        out.before += typed;
        return;
    }
    const qsizetype caret = mark + typed.size() - text.size();
    out.before += typed.left(caret);
    out.after   = typed.mid(caret) + out.after;
}

void TranscriptProcessor::addMixed(const QString& raw, Output& out)
{
    struct Phrase { QStringList words; QString command; };
    QList<Phrase> phrases;
    for (auto it = m_commands.constBegin(); it != m_commands.constEnd(); ++it)
        phrases << Phrase{ it.key().simplified().toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts),
                           it.value() };

    const QList<Word> words = splitWords(raw);
    qsizetype done = 0;   // how much of `raw` is dealt with
    for (qsizetype i = 0; i < words.size(); ) {
        const Phrase* said = nullptr;   // the longest there is
        for (const Phrase& p : phrases) {
            if ((!said || p.words.size() > said->words.size()) && saidAt(words, i, p.words))
                said = &p;
        }
        if (!said) {
            ++i;
            continue;
        }
        // The recognizer's own marks before a command go: all of them where
        // the command is one, else the comma for the pause.
        QString before = raw.mid(done, words.at(i).start - done).trimmed();
        if (!said->command.isEmpty() && isMark(said->command.front()))
            chopMarks(before);
        else if (before.endsWith(QLatin1Char(',')))
            before.chop(1);
        addDictation(before, out);
        addCommand(said->command, out);
        i += said->words.size();
        done = words.at(i - 1).end;   // with the marks after it
    }
    addDictation(raw.mid(done), out);
}

QString TranscriptProcessor::previewPartial(const QString& rawTranscript) const
{
    return m_normalizer.previewPartial(rawTranscript);
}
