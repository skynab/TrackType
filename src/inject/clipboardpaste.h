#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <memory>

QT_BEGIN_NAMESPACE
class QClipboard;
class QMimeData;
QT_END_NAMESPACE

// ─────────────────────────────────────────────────────────────────────────────
//  ClipboardPaste — the clipboard half of TextInjector's paste mode: puts text
//  on the clipboard for a synthesized Ctrl/Cmd+V, then gives the user their
//  clipboard back once the paste has landed.
//
//  The user's clipboard is saved once per burst of pastes: a paste that comes
//  while a restore is still pending keeps the saved copy and pushes the restore
//  back, so the clipboard never ends up holding dictated text.  Everything on
//  it is kept (every format, not only plain text).  If something else replaces
//  the clipboard in the meantime, that is left alone.
//
//  Needs Qt Gui only (no OS input APIs), so it is testable on the offscreen
//  platform.
// ─────────────────────────────────────────────────────────────────────────────
class ClipboardPaste : public QObject
{
    Q_OBJECT
public:
    // How long after the paste the clipboard is restored: long enough for the
    // target app to read it.
    static constexpr int kDefaultRestoreDelayMs = 300;

    explicit ClipboardPaste(QClipboard* clipboard,
                            int restoreDelayMs = kDefaultRestoreDelayMs,
                            QObject* parent = nullptr);
    ~ClipboardPaste() override;   // restores at once if one is pending

    // Put `text` on the clipboard, saving the user's clipboard first unless a
    // restore is already pending, and (re)start the restore delay.
    void setText(const QString& text);

    bool isRestorePending() const { return bool(m_saved); }

    // Give the user's clipboard back now (no-op when nothing is pending).
    void restoreNow();

private:
    QClipboard*                m_clipboard;
    QTimer                     m_timer;
    std::unique_ptr<QMimeData> m_saved;   // the user's clipboard, while ours is on it
    QString                    m_placed;  // what we last put there
};
