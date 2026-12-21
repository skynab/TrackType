#pragma once

#include <QByteArray>
#include <QString>

// What LaunchOnStartup writes, apart from where: the entry files of macOS and
// Linux, and which executable they start.  Built on every OS, so all of it is
// tested on each.
namespace LoginEntry {

// The program to start at login, given this process's executable.  Inside a
// running AppImage that is a file in a mount that is gone once the app quits,
// so it is the AppImage itself.  `appImage` and `appDir` are $APPIMAGE and
// $APPDIR; they count only if `executable` is inside `appDir`, since a program
// started from another AppImage (a terminal, say) inherits that one's.
QString program(const QString& executable, const QString& appImage, const QString& appDir);

// Whether `executable` is in the temporary copy macOS runs a downloaded app
// from until it is moved (App Translocation).
bool isTranslocated(const QString& executable);

// A freedesktop.org autostart entry that runs `program`.
QByteArray desktopEntry(const QString& program);

// A launchd agent named `label` that runs `program` at login.
QByteArray launchAgent(const QString& label, const QString& program);

// Make the file at `path` hold `contents`, creating its folder if needed; one
// that already does is not touched.  Returns an empty string, or why it failed.
QString writeFile(const QString& path, const QByteArray& contents);

// Remove the file at `path`, if there is one.  Returns as writeFile().
QString removeFile(const QString& path);

} // namespace LoginEntry
