#include "loginentry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {
// `program` as the whole of an Exec= value: a quoted argument, then escaped
// again as the string value of a key (the Desktop Entry Specification asks for
// both, in that order), with "%" doubled as it starts a field code.
QString execValue(const QString& program)
{
    QString quoted;
    for (const QChar c : program) {
        if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$')
            || c == QLatin1Char('\\'))
            quoted += QLatin1Char('\\');
        else if (c == QLatin1Char('%'))
            quoted += QLatin1Char('%');
        quoted += c;
    }
    quoted.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    return QLatin1Char('"') + quoted + QLatin1Char('"');
}

QString failure(const QString& path, const QString& why)
{
    return QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(path), why);
}
} // namespace

QString LoginEntry::program(const QString& executable, const QString& appImage,
                            const QString& appDir)
{
    if (!appImage.isEmpty() && !appDir.isEmpty()
        && executable.startsWith(QDir::cleanPath(appDir) + QLatin1Char('/')))
        return appImage;
    return executable;
}

bool LoginEntry::isTranslocated(const QString& executable)
{
    return executable.contains(QLatin1String("/AppTranslocation/"));
}

QByteArray LoginEntry::desktopEntry(const QString& program)
{
    return "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=TrackType\n"
           "Exec=" + execValue(program).toUtf8() + "\n"
           "Hidden=false\n"
           "X-GNOME-Autostart-enabled=true\n";
}

QByteArray LoginEntry::launchAgent(const QString& label, const QString& program)
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\""
           " \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
           "<plist version=\"1.0\">\n"
           "<dict>\n"
           "    <key>Label</key>\n"
           "    <string>" + label.toHtmlEscaped().toUtf8() + "</string>\n"
           "    <key>ProgramArguments</key>\n"
           "    <array>\n"
           "        <string>" + program.toHtmlEscaped().toUtf8() + "</string>\n"
           "    </array>\n"
           "    <key>RunAtLoad</key>\n"
           "    <true/>\n"
           "</dict>\n"
           "</plist>\n";
}

QString LoginEntry::writeFile(const QString& path, const QByteArray& contents)
{
    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == contents)
        return {};
    current.close();

    QDir().mkpath(QFileInfo(path).absolutePath());   // if it fails, so does open()
    QSaveFile file(path);   // the old entry stays until the new one is complete
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()
        || !file.commit())
        return failure(path, file.errorString());
    return {};
}

QString LoginEntry::removeFile(const QString& path)
{
    QFile file(path);
    if (!file.exists() || file.remove())
        return {};
    return failure(path, file.errorString());
}
