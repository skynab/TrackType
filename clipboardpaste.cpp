#include "clipboardpaste.h"

#include <QClipboard>
#include <QMimeData>

namespace {
// A copy of every format in `source` (QMimeData itself cannot be copied, and
// the clipboard's own object changes as soon as anything is set).
std::unique_ptr<QMimeData> cloneMimeData(const QMimeData* source)
{
    auto copy = std::make_unique<QMimeData>();
    if (!source)
        return copy;
    const QStringList formats = source->formats();
    for (const QString& format : formats)
        copy->setData(format, source->data(format));
    return copy;
}
} // namespace

ClipboardPaste::ClipboardPaste(QClipboard* clipboard, int restoreDelayMs, QObject* parent)
    : QObject(parent)
    , m_clipboard(clipboard)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(restoreDelayMs);
    connect(&m_timer, &QTimer::timeout, this, &ClipboardPaste::restoreNow);
}

ClipboardPaste::~ClipboardPaste()
{
    // Quitting right after a paste must not leave dictated text behind.
    restoreNow();
}

void ClipboardPaste::setText(const QString& text)
{
    // Save only the first time: during a burst the clipboard already holds
    // our previous text, not the user's.
    if (!m_saved)
        m_saved = cloneMimeData(m_clipboard->mimeData());
    m_placed = text;
    m_clipboard->setText(text);
    m_timer.start();   // restarts: the restore follows the last paste
}

void ClipboardPaste::restoreNow()
{
    m_timer.stop();
    if (!m_saved)
        return;
    std::unique_ptr<QMimeData> saved = std::move(m_saved);
    // Something else (the user, another app) took the clipboard after our
    // paste: theirs is newer than the copy we saved.
    if (m_clipboard->text() != m_placed)
        return;
    m_clipboard->setMimeData(saved.release());   // the clipboard takes ownership
}
