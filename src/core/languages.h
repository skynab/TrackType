#pragma once

#include <QList>
#include <QString>

// A language as the settings offer it: its code and its name in that language
// (shown untranslated, so people can find their own language).
struct Language
{
    QString code;
    QString nativeName;
};

// The languages TrackType offers, in the order the settings list them.
namespace Languages {

// The language the UI is written in, which needs no translation file.
inline constexpr char kSourceUiLanguage[] = "en";

// Languages the UI can be shown in: English, then one for each
// translations/tracktype_<code>.ts.  CMake compiles and embeds every .ts file
// in that folder; tst_languages checks that this list and the files match.
const QList<Language>& ui();

// Languages speech recognition can be fixed to (whisper codes).  The settings
// also offer "auto" (detect per utterance) ahead of these.
const QList<Language>& speech();

} // namespace Languages
