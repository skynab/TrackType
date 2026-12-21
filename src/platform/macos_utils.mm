#include "macos_utils.h"

#include <QGuiApplication>

#import <AppKit/AppKit.h>

void applyMacOSWindowBehavior(quintptr winId)
{
    // winId() is an NSView* only on the Cocoa platform plugin; on another
    // (offscreen, in the tests) it is an id of its own.
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return;
    NSView*   view   = reinterpret_cast<NSView*>(winId);
    NSWindow* window = [view window];
    if (!window) return;

    // Stationary  — stays visible and doesn't zoom out in Mission Control / Exposé
    // CanJoinAllSpaces — appears on every virtual desktop / Space
    window.collectionBehavior =
        NSWindowCollectionBehaviorStationary |
        NSWindowCollectionBehaviorCanJoinAllSpaces;
}
