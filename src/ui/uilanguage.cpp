#include "uilanguage.h"

#include "languages.h"
#include "logging.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QLocale>
#include <QStandardPaths>
#include <QStringList>
#include <QTranslator>

UiLanguage::UiLanguage(QCoreApplication* app, Loader loader)
    : m_app(app)
    , m_loader(std::move(loader))
    , m_language(QString::fromLatin1(Languages::kSourceUiLanguage))
{
}

UiLanguage::~UiLanguage()
{
    if (m_translator)
        m_app->removeTranslator(m_translator.get());
}

void UiLanguage::setLanguage(const QString& lang)
{
    m_language = lang;
    show(lang);
}

void UiLanguage::preview(const QString& lang)
{
    show(lang);
}

void UiLanguage::endPreview()
{
    show(m_language);
}

// Replace the installed translator with `lang`'s, and lay the windows out in its
// direction.  Nothing happens if `lang`
// is already shown, so committing a preview does not reload or flicker.
void UiLanguage::show(const QString& lang)
{
    if (lang == m_shown)
        return;
    m_shown = lang;

    if (m_translator) {
        m_app->removeTranslator(m_translator.get());
        m_translator.reset();
    }
    if (lang != QLatin1String(Languages::kSourceUiLanguage)) {   // English is the source text
        m_translator = m_loader(lang);
        if (!m_translator)
            qCWarning(lcUi, "no translation for '%s'; showing English", qUtf8Printable(lang));
    }
    // First the direction, so windows that retranslate themselves already have
    // it.  English shown for want of a translation still reads left to right.
    const auto setDirection = [&]{
        if (qobject_cast<QGuiApplication*>(m_app))
            QGuiApplication::setLayoutDirection(m_translator ? QLocale(lang).textDirection()
                                                             : Qt::LeftToRight);
    };
    setDirection();
    if (m_translator) {
        m_app->installTranslator(m_translator.get());
        setDirection();   // some Qt versions (6.2) reset it at each language change
    }
}

std::unique_ptr<QTranslator> UiLanguage::loadTranslator(const QString& lang)
{
    if (lang == QLatin1String(Languages::kSourceUiLanguage))
        return nullptr;

    const QString file = QStringLiteral("tracktype_%1.qm").arg(lang);
    const QStringList candidates = {
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
            + QStringLiteral("/translations/") + file,
        QStringLiteral(":/translations/") + file,
    };
    for (const QString& path : candidates) {
        auto translator = std::make_unique<QTranslator>();
        if (translator->load(path))
            return translator;
    }
    return nullptr;
}
