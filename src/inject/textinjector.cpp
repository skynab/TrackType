#include "textinjector.h"

#include "clipboardpaste.h"
#include "logging.h"

#include <QElapsedTimer>
#include <QString>
#include <QGuiApplication>

namespace {
// Typing runs on the UI thread, which also hands the microphone's audio to the
// recognizer: audio waits (AudioCapture reads it on its own thread) but
// recognition falls behind for as long as typing takes, so it is logged.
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

TextInjector::TextInjector(std::unique_ptr<KeyboardOutput> keyboard)
    : m_keyboard(std::move(keyboard))
{
}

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
        m_keyboard->pressPaste();
        return;
    }

    m_keyboard->typeUnicode(text);
}

void TextInjector::sendBackspaces(int count)
{
    if (count > 0) {
        const TypingTimer timer("backspaces", count);
        m_keyboard->tap(KeyboardOutput::Key::Backspace, count);
    }
}

void TextInjector::moveCursorLeft(int count)
{
    if (count > 0) {
        const TypingTimer timer("left arrows", count);
        m_keyboard->tap(KeyboardOutput::Key::LeftArrow, count);
    }
}
