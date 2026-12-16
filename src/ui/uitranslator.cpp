#include "uitranslator.h"

#include "languages.h"

#include <QStandardPaths>
#include <QStringList>
#include <QTranslator>

QTranslator* loadUiTranslator(const QString& lang, QObject* parent)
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
        auto* translator = new QTranslator(parent);
        if (translator->load(path))
            return translator;
        delete translator;
    }
    return nullptr;
}
