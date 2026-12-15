#pragma once
#include <QtGlobal>

// macOS-only helpers for the UI (macos_utils.mm, compiled on macOS only).

// Sets NSWindowCollectionBehavior so the window stays visible during
// Mission Control / Exposé and follows the user across all Spaces.
void applyMacOSWindowBehavior(quintptr winId);
