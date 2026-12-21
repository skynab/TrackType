// LaunchOnStartup on macOS: a LaunchAgent plist.  (Not SMAppService, which
// identifies the app by its code signature: the builds are not signed with a
// Developer ID.)
// CMake compiles the one launchonstartup_<os> file for the target platform.
#include "launchonstartup.h"

#include "loginentry.h"

#include <QCoreApplication>
#include <QDir>
#include <QString>

QString LaunchOnStartup::set(bool enable)
{
    const QString label = QStringLiteral("com.optitrack.tracktype");
    const QString path  = QDir::homePath() + "/Library/LaunchAgents/" + label + ".plist";
    if (!enable)
        return LoginEntry::removeFile(path);

    const QString program = QCoreApplication::applicationFilePath();
    if (LoginEntry::isTranslocated(program))
        return QCoreApplication::translate("LaunchOnStartup",
            "macOS is running TrackType from a temporary copy. Move TrackType to the "
            "Applications folder and open it from there.");
    return LoginEntry::writeFile(path, LoginEntry::launchAgent(label, program));
}
