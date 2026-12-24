#pragma once

#include <QString>
#include <QMap>
#include "textnormalizer.h"

// The single transform stage between recognition and injection:
//
//     SttEngine::finalTranscript → TranscriptProcessor → TextInjector
//
// processFinal() takes a finalized transcript and returns what to inject.  It is
// the seam where spoken commands are applied: a data-driven command map (spoken
// phrase → output text) is checked first; anything that isn't a command is
// treated as dictation (spacing/capitalization normalized).
//
// A command is an utterance of its own ("new line", with a pause around it).
// With setInlineCommands() it may also stand inside one ("hello comma world"),
// where the phrase can then no longer be dictated as words.  Inline phrases are
// found word by word, so not in languages written without spaces.
//
// The command map is a plain QMap so it is trivial to extend (and is made
// user-editable via the settings "Voice commands" table).  A command's output
// may contain the cursor marker "{|}" to position the caret after injection
// (e.g. brackets → "[]" with the caret between the two).
class TranscriptProcessor
{
public:
    struct Result {
        QString text;            // text to inject ("" = inject nothing)
        int     cursorBack = 0;  // Left-arrow presses after injecting (caret placement)
    };

    TranscriptProcessor();

    void setAutoFormat(bool enabled) { m_normalizer.setEnabled(enabled); }
    // Commands inside an utterance too.  Only with auto-format, which fits
    // them into the sentence.
    void setInlineCommands(bool enabled) { m_inlineCommands = enabled; }
    void reset();

    // The built-in commands (spoken phrase → output).
    static QMap<QString, QString> defaultCommands();

    void setCommands(const QMap<QString, QString>& commands) { m_commands = commands; }
    QMap<QString, QString> commands() const { return m_commands; }

    // Cursor-position marker that may appear in a command's output.
    static const QString CursorMark;   // "{|}"

    // Transform a finalized transcript: a command if it matches, else dictation.
    Result processFinal(const QString& rawTranscript);

    // Live partial preview (dictation formatting only; commands resolve on final).
    QString previewPartial(const QString& rawTranscript) const;

private:
    // The text to inject, on either side of where the caret ends up.
    struct Output { QString before, after; };

    // Normalize a transcript to a command-lookup key (trim, lowercase, drop
    // trailing punctuation the recognizer may append).
    static QString commandKey(const QString& raw);

    void addDictation(const QString& text, Output& out);
    void addCommand(const QString& command, Output& out);
    void addMixed(const QString& raw, Output& out);   // dictation with commands in it

    TextNormalizer         m_normalizer;
    QMap<QString, QString> m_commands;
    bool                   m_inlineCommands = false;
    QChar                  m_dictatedEnd;   // last character, if it was dictated
};
