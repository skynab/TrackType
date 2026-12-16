#include "textinjector.h"

#include "clipboardpaste.h"

#include <QString>
#include <QGuiApplication>

// The platform-independent part: mode dispatch and clipboard paste.  The three
// primitives it calls (injectUnicode, sendPasteShortcut, tapKey) are defined per
// platform in textinjector_win.cpp / textinjector_mac.mm / textinjector_linux.cpp.
TextInjector::TextInjector() = default;
TextInjector::~TextInjector() = default;

void TextInjector::typeText(const QString& text)
{
    if (text.isEmpty())
        return;

    if (m_mode == InjectionMode::ClipboardPaste) {
        if (!m_clipboard)
            m_clipboard = std::make_unique<ClipboardPaste>(QGuiApplication::clipboard());
        m_clipboard->setText(text);   // restores the user's clipboard afterwards
        sendPasteShortcut();
        return;
    }

    injectUnicode(text);
}

void TextInjector::sendBackspaces(int count)
{
    if (count > 0)
        tapKey(Key::Backspace, count);
}

void TextInjector::moveCursorLeft(int count)
{
    if (count > 0)
        tapKey(Key::LeftArrow, count);
}
