#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <QSystemTrayIcon>
#include "application.h"
#include "version.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);   // Qt 6 always enables high-DPI scaling
    app.setApplicationName("TrackType");
    app.setApplicationVersion(QString::fromLatin1(Version::kVersion));
    app.setOrganizationName("TrackType");
    app.setOrganizationDomain("tracktype.app");

#ifdef Q_OS_LINUX
    // Windows and macOS get their app icon from the embedded .ico / bundle .icns;
    // Linux has no embedded equivalent, so set the window icon at runtime (used
    // in the task switcher / window list) and tell the desktop environment which
    // .desktop entry this window belongs to so GNOME/KDE show its icon in the
    // dock and overview (the basename must match the installed TrackType.desktop
    // and the window's WM_CLASS / app_id).
    app.setWindowIcon(QIcon(":/icons/app.svg"));
    app.setDesktopFileName("TrackType");
#endif

    // Don't quit when last window is hidden (keep tray alive)
    app.setQuitOnLastWindowClosed(false);

    // The settings, the UI in their language, the pipeline and the window.
    Application tracktype;

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        QMessageBox::warning(nullptr,
            QCoreApplication::translate("main", "TrackType"),
            QCoreApplication::translate("main",
                "No system tray detected. The application will still run,\n"
                "but you won't be able to hide it to the tray."));
    }

    tracktype.start();
    return app.exec();
}
