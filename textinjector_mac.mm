// TextInjector's primitives on macOS: CoreGraphics keyboard events.  All of
// them need the app to have Accessibility permission (System Settings →
// Privacy & Security → Accessibility).
#include "textinjector.h"

#include <QString>

#import <CoreGraphics/CoreGraphics.h>
#include <string>

namespace {

// Carbon virtual keycodes (kVK_*), stable across keyboard layouts.
constexpr CGKeyCode kVkV         = 9;     // kVK_ANSI_V
constexpr CGKeyCode kVkBackspace = 51;    // kVK_Delete
constexpr CGKeyCode kVkLeftArrow = 123;   // kVK_LeftArrow

} // namespace

// CoreGraphics needs nothing kept open.
struct TextInjector::Backend {};
void TextInjector::BackendDeleter::operator()(Backend* backend) const { delete backend; }

void TextInjector::injectUnicode(const QString& text)
{
    if (text.isEmpty()) return;

    const std::u16string s = text.toStdU16String();
    const UniChar* chars   = reinterpret_cast<const UniChar*>(s.data());
    const UniCharCount len = static_cast<UniCharCount>(s.size());

    // A key event carrying the Unicode string inserts the whole string,
    // independent of the keyboard layout.
    CGEventRef down = CGEventCreateKeyboardEvent(nullptr, 0, true);
    CGEventRef up   = CGEventCreateKeyboardEvent(nullptr, 0, false);
    if (down && up) {
        CGEventKeyboardSetUnicodeString(down, len, chars);
        CGEventKeyboardSetUnicodeString(up,   len, chars);
        CGEventPost(kCGHIDEventTap, down);
        CGEventPost(kCGHIDEventTap, up);
    }
    if (down) CFRelease(down);
    if (up)   CFRelease(up);
}

void TextInjector::tapKey(Key key, int count)
{
    const CGKeyCode code = (key == Key::Backspace) ? kVkBackspace : kVkLeftArrow;
    for (int i = 0; i < count; ++i) {
        CGEventRef down = CGEventCreateKeyboardEvent(nullptr, code, true);
        CGEventRef up   = CGEventCreateKeyboardEvent(nullptr, code, false);
        if (down) { CGEventPost(kCGHIDEventTap, down); CFRelease(down); }
        if (up)   { CGEventPost(kCGHIDEventTap, up);   CFRelease(up); }
    }
}

void TextInjector::sendPasteShortcut()
{
    CGEventRef down = CGEventCreateKeyboardEvent(nullptr, kVkV, true);
    CGEventRef up   = CGEventCreateKeyboardEvent(nullptr, kVkV, false);
    if (down) {
        CGEventSetFlags(down, kCGEventFlagMaskCommand);
        CGEventPost(kCGHIDEventTap, down);
        CFRelease(down);
    }
    if (up) {
        CGEventSetFlags(up, kCGEventFlagMaskCommand);
        CGEventPost(kCGHIDEventTap, up);
        CFRelease(up);
    }
}
