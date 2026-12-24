#include "textinjector.h"

#include "clipboardpaste.h"
#include "logging.h"

#include <QElapsedTimer>
#include <QString>
#include <QGuiApplication>

namespace {
// Typing runs on the UI thread, which does nothing else meanwhile (audio goes to
// the recognizer without it), so how long it takes is logged.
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

QString TextInjector::explain(KeyboardOutput::Result result)
{
    switch (result) {
    case KeyboardOutput::Result::Ok:
        return {};
    case KeyboardOutput::Result::NoPermission:
        return tr("TrackType needs Accessibility permission to type into other apps. "
                  "Allow it in System Settings, under Privacy & Security.");
    case KeyboardOutput::Result::AwaitingUser:
        return tr("Allow TrackType to control the keyboard when your desktop asks, "
                  "then start dictating again.");
    case KeyboardOutput::Result::NoKeyboard:
        return tr("TrackType cannot type here: there is no X display, and it has "
                  "no access to /dev/uinput.");
    case KeyboardOutput::Result::Refused:
        break;
    }
    return tr("The system did not accept the keystrokes, so the text was not typed.");
}

QString TextInjector::typingProblem()
{
    return explain(m_keyboard->check());
}

QString TextInjector::prepare()
{
    const KeyboardOutput::Result result = m_keyboard->check();
    if (result == KeyboardOutput::Result::NoPermission
        || result == KeyboardOutput::Result::AwaitingUser)
        m_keyboard->requestPermission();
    return explain(result);
}

QString TextInjector::typeText(const QString& text)
{
    if (text.isEmpty())
        return {};
    const TypingTimer timer(m_mode == InjectionMode::ClipboardPaste ? "characters pasted"
                                                                   : "characters typed",
                            int(text.size()));

    if (m_mode == InjectionMode::ClipboardPaste) {
        if (!m_clipboard)
            m_clipboard = std::make_unique<ClipboardPaste>(QGuiApplication::clipboard());
        m_clipboard->setText(text);   // restores the user's clipboard afterwards
        return explain(m_keyboard->pressPaste());
    }

    return explain(m_keyboard->typeUnicode(text));
}

QString TextInjector::sendBackspaces(int count)
{
    if (count <= 0)
        return {};
    const TypingTimer timer("backspaces", count);
    return explain(m_keyboard->tap(KeyboardOutput::Key::Backspace, count));
}

QString TextInjector::moveCursorLeft(int count)
{
    if (count <= 0)
        return {};
    const TypingTimer timer("left arrows", count);
    return explain(m_keyboard->tap(KeyboardOutput::Key::LeftArrow, count));
}
