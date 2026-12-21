#include "textinjector.h"

#include "clipboardpaste.h"
#include "logging.h"

#include <QElapsedTimer>
#include <QString>
#include <QGuiApplication>

namespace {
// Typing runs on the UI thread, which also reads the microphone, so how long
// it blocks matters (see AudioCapture's full-buffer warning).
class TypingTimer
{
public:
    TypingTimer(const char* what, int count) : m_what(what), m_count(count) { m_timer.start(); }
    ~TypingTimer()
    {
        qCDebug(lcInject, "%d %s in %lld ms", m_count, m_what, qlonglong(m_timer.elapsed()));
    }

private:
    const char*   m_what;
    int           m_count;
    QElapsedTimer m_timer;
};
} // namespace

// The platform-independent part: mode dispatch and clipboard paste.  The three
// primitives it calls (injectUnicode, sendPasteShortcut, tapKey) are defined per
// platform in textinjector_win.cpp / textinjector_mac.mm / textinjector_linux.cpp.
TextInjector::TextInjector() = default;
TextInjector::~TextInjector() = default;

void TextInjector::typeText(const QString& text)
{
    if (text.isEmpty())
        return;
    const TypingTimer timer(m_mode == InjectionMode::ClipboardPaste ? "characters pasted"
                                                                   : "characters typed",
                            int(text.size()));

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
    if (count > 0) {
        const TypingTimer timer("backspaces", count);
        tapKey(Key::Backspace, count);
    }
}

void TextInjector::moveCursorLeft(int count)
{
    if (count > 0) {
        const TypingTimer timer("left arrows", count);
        tapKey(Key::LeftArrow, count);
    }
}
