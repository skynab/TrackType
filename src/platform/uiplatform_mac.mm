#include "uiplatform.h"

#include <QGuiApplication>
#include <QWidget>

#import <AppKit/AppKit.h>

void UiPlatform::showOnAllSpaces(QWidget* widget)
{
    // winId() is an NSView* only on the Cocoa platform plugin; on another
    // (offscreen, in the tests) it is an id of its own.
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return;
    NSView*   view   = reinterpret_cast<NSView*>(widget->winId());
    NSWindow* window = [view window];
    if (!window) return;

    // Stationary  — stays visible and doesn't zoom out in Mission Control / Exposé
    // CanJoinAllSpaces — appears on every virtual desktop / Space
    window.collectionBehavior =
        NSWindowCollectionBehaviorStationary |
        NSWindowCollectionBehaviorCanJoinAllSpaces;
}

QUrl UiPlatform::typingPermissionPage()
{
    // Privacy & Security → Accessibility
    return QUrl(QStringLiteral("x-apple.systempreferences:"
                               "com.apple.preference.security?Privacy_Accessibility"));
}
