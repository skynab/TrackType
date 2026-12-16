// LaunchOnStartup on Linux: an XDG autostart entry.
// CMake compiles the one launchonstartup_<os> file for the target platform.
#include "launchonstartup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QString>
#include <QTextStream>

void LaunchOnStartup::set(bool enable)
{
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart";
    const QString path = dir + "/tracktype.desktop";
    if (!enable) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(dir);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QTextStream out(&f);
    out << "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=TrackType\n"
           "Exec=" << QCoreApplication::applicationFilePath() << "\n"
           "Hidden=false\n"
           "X-GNOME-Autostart-enabled=true\n";
}
