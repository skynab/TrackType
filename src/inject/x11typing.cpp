#include "x11typing.h"

namespace X11Typing {

Keyboard Keyboard::fromCoreMap(const KeySym* map, int minKeycode, int maxKeycode,
                               int perKeycode, bool canShift)
{
    Keyboard kb;
    if (!map || perKeycode <= 0)
        return kb;

    const auto at = [&](int keycode, int column) {
        return map[(keycode - minKeycode) * perKeycode + column];
    };

    for (int kc = minKeycode; kc <= maxKeycode; ++kc) {
        bool empty = true;
        for (int j = 0; j < perKeycode && empty; ++j)
            empty = at(kc, j) == kNoSymbol;
        if (empty)
            kb.spares << kc;
    }

    // The plain level first, so a keysym on several keys is typed without
    // Shift where it can be.
    const int levels = canShift ? qMin(perKeycode, 2) : 1;
    for (int level = 0; level < levels; ++level) {
        for (int kc = minKeycode; kc <= maxKeycode; ++kc) {
            const KeySym ks = at(kc, level);
            if (ks != kNoSymbol && !kb.keys.contains(ks))
                kb.keys.insert(ks, Key{kc, level == 1});
        }
    }
    return kb;
}

Plan plan(const QList<KeySym>& keysyms, const Keyboard& keyboard)
{
    Plan p;
    Step step;
    QHash<KeySym, int> remapped;   // this step's remaps: keysym → spare

    for (const KeySym ks : keysyms) {
        if (const auto it = keyboard.keys.constFind(ks); it != keyboard.keys.constEnd()) {
            step.presses << *it;
            continue;
        }
        if (keyboard.spares.isEmpty()) {
            ++p.dropped;
            continue;
        }
        if (const auto it = remapped.constFind(ks); it != remapped.constEnd()) {
            step.presses << Key{*it, false};
            continue;
        }
        // Every spare is taken this step: press what is planned, then remap
        // them again.
        if (remapped.size() == keyboard.spares.size()) {
            p.steps << step;
            step = Step{};
            remapped.clear();
        }
        const int spare = keyboard.spares.at(remapped.size());
        remapped.insert(ks, spare);
        step.remaps << std::make_pair(spare, ks);
        step.presses << Key{spare, false};
        if (!p.usedSpares.contains(spare))
            p.usedSpares << spare;
    }
    if (!step.presses.isEmpty())
        p.steps << step;
    return p;
}

} // namespace X11Typing
