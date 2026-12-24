#pragma once

#include <QString>
#include <QTranslator>   // complete: the Loader's unique_ptr is built in callers
#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE
class QCoreApplication;
QT_END_NAMESPACE

// ─────────────────────────────────────────────────────────────────────────────
//  UiLanguage — the language the UI is shown in, and the one owner of its
//  translator.
//
//  At most one TrackType translator is installed at any time, so tr() always
//  means exactly the language shown: English (the source language) is simply
//  no translator.  The Settings dialog previews a language while the user
//  picks one; ending the preview goes back to the language in use, and
//  setLanguage() makes the previewed one stick.
//
//  Installing or removing a translator sends QEvent::LanguageChange to every
//  widget; windows retranslate themselves in changeEvent().
//
//  The language also sets the direction the UI is laid out in: Arabic and Urdu
//  mirror it.  Qt does that for layouts and standard widgets; what shows text
//  of its own direction (the transcript, the command table) sets that itself.
// ─────────────────────────────────────────────────────────────────────────────
class UiLanguage
{
public:
    // The translator for a language, or nullptr if there is none.
    using Loader = std::function<std::unique_ptr<QTranslator>(const QString& lang)>;

    // Translators are installed on `app`, loaded by `loader`.
    explicit UiLanguage(QCoreApplication* app, Loader loader = &UiLanguage::loadTranslator);
    ~UiLanguage();   // removes the installed translator

    UiLanguage(const UiLanguage&) = delete;
    UiLanguage& operator=(const UiLanguage&) = delete;

    // The language in use (a Languages::ui() code), and the one shown, which
    // differs only during a preview.
    QString language() const { return m_language; }
    QString shown() const    { return m_shown; }

    // Use `lang` from now on.  If it is being previewed, the preview simply
    // becomes permanent.
    void setLanguage(const QString& lang);

    // Show `lang` for now, without changing language().
    void preview(const QString& lang);

    // Back to language() after a preview (no-op otherwise).
    void endPreview();

    // The app's translator for `lang` (a Languages::ui() code such as "fr" or
    // "zh_CN"), from the compiled tracktype_<lang>.qm:
    //   1. <AppLocalDataLocation>/translations/  — a file dropped here overrides
    //      the bundled one (compile it from the .ts with lrelease first)
    //   2. :/translations/                       — built in (CMake embeds every
    //      translations/*.ts, compiled by lrelease)
    // nullptr for the source language (English) or when neither exists.
    static std::unique_ptr<QTranslator> loadTranslator(const QString& lang);

private:
    void show(const QString& lang);

    QCoreApplication*            m_app;
    Loader                       m_loader;
    QString                      m_language;   // in use
    QString                      m_shown;      // on screen (empty until the first show)
    std::unique_ptr<QTranslator> m_translator; // installed on m_app, if any
};
