// LaunchOnStartup on macOS: a LaunchAgent plist.
// CMake compiles the one launchonstartup_<os> file for the target platform.
#include "launchonstartup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QTextStream>

void LaunchOnStartup::set(bool enable)
{
    const QString plist =
        QDir::homePath() + "/Library/LaunchAgents/com.optitrack.tracktype.plist";
    if (!enable) {
        QFile::remove(plist);
        return;
    }
    QDir().mkpath(QFileInfo(plist).absolutePath());
    QFile f(plist);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QTextStream out(&f);
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\""
           " \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
           "<plist version=\"1.0\">\n"
           "<dict>\n"
           "    <key>Label</key>\n"
           "    <string>com.optitrack.tracktype</string>\n"
           "    <key>ProgramArguments</key>\n"
           "    <array>\n"
           "        <string>" << QCoreApplication::applicationFilePath() << "</string>\n"
           "    </array>\n"
           "    <key>RunAtLoad</key>\n"
           "    <true/>\n"
           "</dict>\n"
           "</plist>\n";
}
