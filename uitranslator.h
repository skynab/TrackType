#pragma once

#include <QString>

class QObject;
class QTranslator;

// The translator for UI language `lang` (a Languages::ui() code such as "fr" or
// "zh_CN"), loaded from the compiled tracktype_<lang>.qm:
//   1. <AppLocalDataLocation>/translations/  — a file dropped here overrides the
//      bundled one (compile it from the .ts with lrelease first)
//   2. :/translations/                       — built in (CMake embeds every
//      translations/*.ts, compiled by lrelease)
// Returns nullptr for the source language (English) or when neither exists.
QTranslator* loadUiTranslator(const QString& lang, QObject* parent = nullptr);
