// KeyboardOutput on macOS: CoreGraphics keyboard events.  All of them need
// the app to have Accessibility permission (System Settings → Privacy &
// Security → Accessibility).
#include "textinjector.h"

#include "keystrokes.h"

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

// Post `down` then `up`, and release both; false if either was not created.
bool postAndRelease(CGEventRef down, CGEventRef up)
{
    const bool ok = down && up;
    if (ok) {
        CGEventPost(kCGHIDEventTap, down);
        CGEventPost(kCGHIDEventTap, up);
    }
    if (down) CFRelease(down);
    if (up)   CFRelease(up);
    return ok;
}

// CoreGraphics needs nothing kept open.
class MacKeyboard final : public KeyboardOutput
{
public:
    Result check() override;
    void requestPermission() override;
    Result typeUnicode(const QString& text) override;
    Result pressPaste() override;
    Result tap(Key key, int count) override;

private:
    bool m_requested = false;
};

} // namespace

std::unique_ptr<KeyboardOutput> KeyboardOutput::system()
{
    return std::make_unique<MacKeyboard>();
}

// Without Accessibility permission macOS drops the events without a word, so
// ask before posting any.  It can be granted or taken away at any time.
KeyboardOutput::Result MacKeyboard::check()
{
    return AXIsProcessTrusted() ? Result::Ok : Result::NoPermission;
}

// The system's own dialog, which also lists TrackType under Accessibility, so
// the user only has to switch it on.  Once per run: after that the error says
// where to go.
void MacKeyboard::requestPermission()
{
    if (m_requested)
        return;
    m_requested = true;
    const void* keys[]   = { kAXTrustedCheckOptionPrompt };
    const void* values[] = { kCFBooleanTrue };
    CFDictionaryRef options = CFDictionaryCreate(
        kCFAllocatorDefault, keys, values, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    AXIsProcessTrustedWithOptions(options);
    CFRelease(options);
}

KeyboardOutput::Result MacKeyboard::typeUnicode(const QString& text)
{
    if (const Result r = check(); r != Result::Ok)
        return r;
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
        }
        if (!postAndRelease(down, up))
            return Result::Refused;
    }
    return Result::Ok;
}

KeyboardOutput::Result MacKeyboard::tap(Key key, int count)
{
    if (const Result r = check(); r != Result::Ok)
        return r;
    const CGKeyCode code = (key == Key::Backspace) ? kVkBackspace : kVkLeftArrow;
    for (int i = 0; i < count; ++i) {
        CGEventRef down = CGEventCreateKeyboardEvent(nullptr, code, true);
        CGEventRef up   = CGEventCreateKeyboardEvent(nullptr, code, false);
        if (!postAndRelease(down, up))
            return Result::Refused;
    }
    return Result::Ok;
}

KeyboardOutput::Result MacKeyboard::pressPaste()
{
    if (const Result r = check(); r != Result::Ok)
        return r;
    CGEventRef down = CGEventCreateKeyboardEvent(nullptr, kVkV, true);
    CGEventRef up   = CGEventCreateKeyboardEvent(nullptr, kVkV, false);
    if (down) CGEventSetFlags(down, kCGEventFlagMaskCommand);
    if (up)   CGEventSetFlags(up,   kCGEventFlagMaskCommand);
    return postAndRelease(down, up) ? Result::Ok : Result::Refused;
}
