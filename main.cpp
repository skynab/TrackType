#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <QSettings>
#include <QSystemTrayIcon>
#include "appsettings.h"
#include "mainwindow.h"
#include "translations/tsparser.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);   // Qt 6 always enables high-DPI scaling
    app.setApplicationName("TrackType");
    app.setApplicationVersion(QStringLiteral(TRACKTYPE_VERSION));   // from CMake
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

    AppSettings settings;
    {
        const QSettings store("TrackType", "TrackType");
        settings = AppSettings::load(store);
    }

    // Install translator for the saved language before any UI is created.
    // The pointer is passed to MainWindow so it can remove it when the user
    // switches languages (e.g. back to English); MainWindow takes ownership.
    QTranslator* startupTranslator = loadBestTranslator(settings.language, &app);
    if (startupTranslator)
        app.installTranslator(startupTranslator);

    // Don't quit when last window is hidden (keep tray alive)
    app.setQuitOnLastWindowClosed(false);

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        QMessageBox::warning(nullptr,
            QCoreApplication::translate("main", "TrackType"),
            QCoreApplication::translate("main",
                "No system tray detected. The application will still run,\n"
                "but you won't be able to hide it to the tray."));
    }

    MainWindow w(settings, startupTranslator);

    // Honour "start minimized to tray" by not showing the window at all, so it
    // never flashes on screen and then hides.
    if (!settings.startMinimized)
        w.show();

    return app.exec();
}
