#include "uiplatform.h"

// Windows and Linux: windows need nothing special, and typing into other apps
// takes no permission the user could grant.

void UiPlatform::showOnAllSpaces(QWidget*) {}

QUrl UiPlatform::typingPermissionPage()
{
    return {};
}
