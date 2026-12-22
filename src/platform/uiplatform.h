#pragma once

#include <QUrl>

QT_BEGIN_NAMESPACE
class QWidget;
QT_END_NAMESPACE

// What the windows need that differs between OSes, so that they need no
// per-OS #if.  Only macOS has anything to do (uiplatform_mac.mm); on Windows
// and Linux it is all empty (uiplatform_other.cpp).
namespace UiPlatform {

// Keep `window` visible on every Space and during Mission Control / Exposé.
// Creates its native window, which setWindowFlags() replaces: call it again
// after that.  Does nothing on macOS on another platform plugin than Cocoa
// (offscreen, say), nor on the other OSes.
void showOnAllSpaces(QWidget* window);

// The page of the system's settings where the user lets TrackType type into
// other apps; empty where there is no such permission.
QUrl typingPermissionPage();

} // namespace UiPlatform
