#include "theme.h"

#include <QRegularExpression>
#include <QtGlobal>

namespace {
struct Entry {
    const char* token;
    const char* colour;
};

const Entry kPalette[] = {
    { "background",          Theme::Background },
    { "surface",             Theme::Surface },
    { "accent",              Theme::Accent },
    { "accent-hover",        Theme::AccentHover },
    { "accent-pressed",      Theme::AccentPressed },
    { "accent-dim",          Theme::AccentDim },
    { "button",              Theme::Button },
    { "button-hover",        Theme::ButtonHover },
    { "button-pressed",      Theme::ButtonPressed },
    { "flat-button",         Theme::FlatButton },
    { "flat-button-hover",   Theme::FlatButtonHover },
    { "border",              Theme::Border },
    { "divider",             Theme::Divider },
    { "text",                Theme::Text },
    { "text-muted",          Theme::TextMuted },
    { "text-faint",          Theme::TextFaint },
    { "glyph",               Theme::Glyph },
    { "danger",              Theme::Danger },
    { "danger-pressed",      Theme::DangerPressed },
    { "overlay",             Theme::Overlay },
    { "status-idle",         Theme::StatusIdle },
    { "status-listening",    Theme::StatusListening },
    { "status-transcribing", Theme::StatusTranscribing },
    { "status-paused",       Theme::StatusPaused },
};

const char* colourFor(QStringView token)
{
    for (const Entry& e : kPalette) {
        if (token == QLatin1String(e.token))
            return e.colour;
    }
    return nullptr;
}
} // namespace

QString Theme::css(const char* sheet)
{
    // The whole hyphenated name is one token, so "@accent-hover" is never
    // read as "@accent" followed by "-hover".
    static const QRegularExpression token(QStringLiteral("@([a-z]+(?:-[a-z]+)*)"));

    const QString in = QString::fromUtf8(sheet);
    QString out;
    out.reserve(in.size());
    qsizetype done = 0;
    for (auto it = token.globalMatch(in); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        out += QStringView(in).mid(done, m.capturedStart() - done);
        if (const char* colour = colourFor(m.capturedView(1))) {
            out += QLatin1String(colour);
        } else {
            qWarning("Theme: unknown colour token '%s'", qPrintable(m.captured(0)));
            out += m.capturedView(0);
        }
        done = m.capturedEnd();
    }
    out += QStringView(in).mid(done);
    return out;
}

QString Theme::primaryButtonCss()
{
    return css(R"(
QPushButton {
    background: @accent;
    color: @surface;
    border: none;
    border-radius: 4px;
    padding: 6px 18px;
    font-weight: bold;
}
QPushButton:hover   { background: @accent-hover; }
QPushButton:pressed { background: @accent-pressed; }
)");
}
