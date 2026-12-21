// LaunchOnStartup on Linux: an XDG autostart entry.
// CMake compiles the one launchonstartup_<os> file for the target platform.
#include "launchonstartup.h"

#include "loginentry.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>

QString LaunchOnStartup::set(bool enable)
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                       + "/autostart/tracktype.desktop";
    if (!enable)
        return LoginEntry::removeFile(path);

    // Resolved, as applicationFilePath() is.
    const QString appDir = QFileInfo(qEnvironmentVariable("APPDIR")).canonicalFilePath();
    return LoginEntry::writeFile(path, LoginEntry::desktopEntry(LoginEntry::program(
        QCoreApplication::applicationFilePath(), qEnvironmentVariable("APPIMAGE"), appDir)));
}
