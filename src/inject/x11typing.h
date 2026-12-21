#pragma once

#include <QHash>
#include <QList>
#include <utility>

// ─────────────────────────────────────────────────────────────────────────────
//  X11Typing — what to press, and which keys to remap first, to type a text
//  through XTest (textinjector_linux.cpp).  No X calls: the backend reads the
//  keyboard map, hands it here, and carries out the plan, so the planning is
//  tested on every platform.
//
//  A character on the keyboard (at the plain or the Shift level of the first
//  layout group) is typed with that key, which costs no round trip to the X
//  server.  Any other is typed through a spare keycode (one with no keysym),
//  remapped to it for the purpose: one batch of remaps (as many characters as
//  there are spares), one round trip, then the presses.  Typing English text
//  usually needs no remapping at all.
//
//  Caps Lock is not looked at: with it on, a letter typed at the plain level
//  comes out in capitals, as it would from the keyboard.
// ─────────────────────────────────────────────────────────────────────────────
namespace X11Typing {

using KeySym = unsigned long;           // X11's KeySym (an XID)
inline constexpr KeySym kNoSymbol = 0;  // X11's NoSymbol

// A key press: the keycode, with Shift held or not.
struct Key
{
    int  keycode = 0;
    bool shift   = false;
    bool operator==(const Key& o) const { return keycode == o.keycode && shift == o.shift; }
};

// The keyboard as typing sees it.
struct Keyboard
{
    QHash<KeySym, Key> keys;   // keysyms a key types as it is
    QList<int>         spares; // keycodes with no keysym at all: free to remap

    // From the core keyboard map (XGetKeyboardMapping: `perKeycode` keysyms
    // for each keycode from `minKeycode` to `maxKeycode`).  Only the first
    // group's two levels count (columns 0 and 1); the plain level is preferred
    // when a keysym is on several keys.  `canShift`: there is a Shift key to
    // hold, without which only the plain level counts.
    static Keyboard fromCoreMap(const KeySym* map, int minKeycode, int maxKeycode,
                                int perKeycode, bool canShift);
};

// One round of typing: remap these spares (keycode → keysym), then press these
// keys, in order.
struct Step
{
    QList<std::pair<int, KeySym>> remaps;
    QList<Key>                    presses;
};

struct Plan
{
    QList<Step> steps;
    QList<int>  usedSpares;   // every spare remapped, to clear afterwards
    int         dropped = 0;  // keysyms neither on the keyboard nor remappable (no spare)
};

// How to type `keysyms`, in order, on `keyboard`.
Plan plan(const QList<KeySym>& keysyms, const Keyboard& keyboard);

} // namespace X11Typing
