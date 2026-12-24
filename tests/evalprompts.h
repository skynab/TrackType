#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What to record for the dictation eval (tests/eval/prompts.txt), one clip a
// line:
//     name | what to say
//     name | | what to do instead, for a clip without speech
// Blank lines and lines starting with # are left out.
struct EvalPrompt
{
    QString name;     // of the clip's .wav and .txt
    QString say;      // the reference text; empty for a clip without speech
    QString action;   // what to do instead of speaking

    // The prompts in `text`; a line that is not one goes to `problems`.
    static QList<EvalPrompt> parse(const QString& text, QStringList* problems)
    {
        QList<EvalPrompt> prompts;
        QStringList names;
        for (const QString& raw : text.split(QLatin1Char('\n'))) {
            const QString line = raw.trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            const QStringList part = line.split(QLatin1Char('|'));
            EvalPrompt p{part.at(0).trimmed(), part.value(1).trimmed(), part.value(2).trimmed()};
            const bool plainName = !p.name.isEmpty() && !p.name.contains(QLatin1Char('/'))
                                   && !p.name.contains(QLatin1Char('\\'));
            // Something to say or something to do, not both.
            if (part.size() > 3 || !plainName || names.contains(p.name)
                || p.say.isEmpty() == p.action.isEmpty()) {
                *problems << line;
                continue;
            }
            names << p.name;
            prompts << p;
        }
        return prompts;
    }
};
