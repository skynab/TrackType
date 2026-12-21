#pragma once
#include <QtGlobal>

// macOS-only helpers for the UI (macos_utils.mm, compiled on macOS only).

// Sets NSWindowCollectionBehavior so the window stays visible during
// Mission Control / Exposé and follows the user across all Spaces.  Does
// nothing on another platform plugin than Cocoa (offscreen, say).
void applyMacOSWindowBehavior(quintptr winId);
