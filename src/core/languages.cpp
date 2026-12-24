#include "languages.h"

namespace Languages {

const QList<Language>& ui()
{
    static const QList<Language> list = {
        {QStringLiteral("en"),    QStringLiteral("English")},
        {QStringLiteral("cs"),    QStringLiteral("Čeština")},
        {QStringLiteral("fr"),    QStringLiteral("Français")},
        {QStringLiteral("es"),    QStringLiteral("Español")},
        {QStringLiteral("zh_CN"), QStringLiteral("中文简体")},
        {QStringLiteral("ja"),    QStringLiteral("日本語")},
        {QStringLiteral("ko"),    QStringLiteral("한국어")},
        {QStringLiteral("hi"),    QStringLiteral("हिन्दी")},
        {QStringLiteral("ar"),    QStringLiteral("العربية")},
        {QStringLiteral("bn"),    QStringLiteral("বাংলা")},
        {QStringLiteral("pt"),    QStringLiteral("Português")},
        {QStringLiteral("ru"),    QStringLiteral("Русский")},
        {QStringLiteral("ur"),    QStringLiteral("اردو")},
    };
    return list;
}

const QList<Language>& speech()
{
    static const QList<Language> list = {
        {QStringLiteral("en"), QStringLiteral("English")},
        {QStringLiteral("fr"), QStringLiteral("Français")},
        {QStringLiteral("es"), QStringLiteral("Español")},
        {QStringLiteral("de"), QStringLiteral("Deutsch")},
        {QStringLiteral("it"), QStringLiteral("Italiano")},
        {QStringLiteral("pt"), QStringLiteral("Português")},
        {QStringLiteral("ru"), QStringLiteral("Русский")},
        {QStringLiteral("zh"), QStringLiteral("中文")},
        {QStringLiteral("ja"), QStringLiteral("日本語")},
        {QStringLiteral("ko"), QStringLiteral("한국어")},
        {QStringLiteral("cs"), QStringLiteral("Čeština")},
        {QStringLiteral("hi"), QStringLiteral("हिन्दी")},
        {QStringLiteral("ar"), QStringLiteral("العربية")},
        {QStringLiteral("bn"), QStringLiteral("বাংলা")},
        {QStringLiteral("ur"), QStringLiteral("اردو")},
    };
    return list;
}

} // namespace Languages
