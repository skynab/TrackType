// KeyboardOutput on macOS: CoreGraphics keyboard events.  All of them need
// the app to have Accessibility permission (System Settings → Privacy &
// Security → Accessibility).
#include "textinjector.h"

#include "keystrokes.h"
#include "logging.h"

#include <QString>

#import <ApplicationServices/ApplicationServices.h>   // AXIsProcessTrusted
#import <CoreGraphics/CoreGraphics.h>
#include <string>

namespace {

// Carbon virtual keycodes (kVK_*), stable across keyboard layouts.
constexpr CGKeyCode kVkV         = 9;     // kVK_ANSI_V
constexpr CGKeyCode kVkBackspace = 51;    // kVK_Delete
constexpr CGKeyCode kVkLeftArrow = 123;   // kVK_LeftArrow

// The most UTF-16 units of a key event's Unicode string that receivers take.
constexpr int kMaxUnitsPerEvent = 20;

// Without Accessibility permission macOS drops the events without a word, so
// say so (once until it is granted, rather than at every keystroke).
void warnIfUntrusted()
{
    static bool reported = false;
    if (AXIsProcessTrusted()) {
        reported = false;
        return;
    }
    if (!reported) {
        reported = true;
        qCWarning(lcInject, "no Accessibility permission: macOS drops the keystrokes "
                  "(System Settings > Privacy & Security > Accessibility)");
    }
}

// CoreGraphics needs nothing kept open.
class MacKeyboard final : public KeyboardOutput
{
public:
    void typeUnicode(const QString& text) override;
    void pressPaste() override;
    void tap(Key key, int count) override;
};

} // namespace

std::unique_ptr<KeyboardOutput> KeyboardOutput::system()
{
    return std::make_unique<MacKeyboard>();
}

void MacKeyboard::typeUnicode(const QString& text)
{
    warnIfUntrusted();
    // A key event carrying a Unicode string inserts the whole string,
    // independent of the keyboard layout.  But receivers read at most 20 UTF-16
    // units from one event and drop the rest, so longer text goes out as
    // several events, cut only between characters.
    for (const QString& piece : Keystrokes::chunks(text, kMaxUnitsPerEvent)) {
        const std::u16string s = piece.toStdU16String();
        const UniChar* chars   = reinterpret_cast<const UniChar*>(s.data());
        const UniCharCount len = static_cast<UniCharCount>(s.size());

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
}

void MacKeyboard::tap(Key key, int count)
{
    warnIfUntrusted();
    const CGKeyCode code = (key == Key::Backspace) ? kVkBackspace : kVkLeftArrow;
    for (int i = 0; i < count; ++i) {
        CGEventRef down = CGEventCreateKeyboardEvent(nullptr, code, true);
        CGEventRef up   = CGEventCreateKeyboardEvent(nullptr, code, false);
        if (down) { CGEventPost(kCGHIDEventTap, down); CFRelease(down); }
        if (up)   { CGEventPost(kCGHIDEventTap, up);   CFRelease(up); }
    }
}

void MacKeyboard::pressPaste()
{
    warnIfUntrusted();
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
