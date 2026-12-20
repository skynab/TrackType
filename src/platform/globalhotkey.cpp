#include "globalhotkey.h"

// The platform-independent part.  registerNative() and GlobalHotkey::Native are
// defined per platform: globalhotkey_win.cpp / globalhotkey_mac.mm /
// globalhotkey_linux.cpp.

// The first chord (key + modifiers) of a QKeySequence; 0 when it is empty.
static int firstChord(const QKeySequence& seq)
{
    return seq.isEmpty() ? 0 : seq[0].toCombined();
}

bool GlobalHotkey::supportsKey(const QKeySequence& seq)
{
    const int combined = firstChord(seq);
    return combined == 0 || mapsKey(combined & ~Qt::KeyboardModifierMask);
}

GlobalHotkey::GlobalHotkey(QObject* parent) : QObject(parent) {}

GlobalHotkey::~GlobalHotkey() = default;   // m_native unregisters

bool GlobalHotkey::setShortcut(const QKeySequence& seq)
{
    m_native.reset();   // unregister the previous hotkey first
    m_seq = seq;
    const int combined = firstChord(seq);
    if (combined == 0)
        return true;   // cleared
    const int key  = combined & ~Qt::KeyboardModifierMask;
    const int mods = combined & Qt::KeyboardModifierMask;
    m_native = registerNative(key, mods);
    return m_native != nullptr;
}
