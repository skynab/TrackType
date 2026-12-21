#pragma once

#include <QString>

// Starting TrackType when the user logs in, through each OS's own mechanism:
//   Windows — a value under HKCU\...\CurrentVersion\Run
//   macOS   — a LaunchAgent plist in ~/Library/LaunchAgents
//   Linux   — an XDG autostart .desktop entry in ~/.config/autostart
namespace LaunchOnStartup {

// Register this executable to start at login, or remove the registration.
// Enabling rewrites the entry, so it also repairs one that was deleted or
// points at an old executable path.  Returns an empty string, or why it could
// not be done (for the UI).
QString set(bool enable);

} // namespace LaunchOnStartup
