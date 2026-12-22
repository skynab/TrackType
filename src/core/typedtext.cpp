#include "typedtext.h"

#include "keystrokes.h"
#include "textsink.h"

QString TypedText::showPartial(const QString& text)
{
    if (m_partial > 0) {
        const QString error = m_sink->sendBackspaces(m_partial);
        if (!error.isEmpty())
            return error;   // the previous partial is still on screen
        m_partial = 0;
    }
    const QString error = m_sink->typeText(text);
    if (error.isEmpty())
        m_partial = Keystrokes::count(text);
    return error;
}

QString TypedText::commit(const QString& text, int cursorBack)
{
    QString error;
    if (m_partial > 0)
        error = m_sink->sendBackspaces(m_partial);
    m_partial = 0;
    if (error.isEmpty()) {
        if (text.isEmpty())
            return {};
        error = m_sink->typeText(text);
        if (error.isEmpty() && cursorBack > 0)
            error = m_sink->moveCursorLeft(cursorBack);
    }
    m_committed = error.isEmpty() && cursorBack == 0 ? Keystrokes::count(text) : 0;
    return error;
}

QString TypedText::undo()
{
    if (m_committed <= 0)
        return {};
    const QString error = m_sink->sendBackspaces(m_partial + m_committed);
    m_committed = 0;
    if (error.isEmpty())
        m_partial = 0;   // else still on screen, for the final to delete
    return error;
}
