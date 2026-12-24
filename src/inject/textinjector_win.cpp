// KeyboardOutput on Windows: SendInput (KEYEVENTF_UNICODE for text).
#include "textinjector.h"

#include "logging.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vector>

namespace {
// SendInput, saying when it inserted fewer events than asked.  (Typing into a
// window of an app running as administrator is blocked without any sign,
// neither here nor in GetLastError(), so that still counts as Ok.)
KeyboardOutput::Result sendInput(INPUT* events, UINT count)
{
    const UINT sent = SendInput(count, events, sizeof(INPUT));
    if (sent == count)
        return KeyboardOutput::Result::Ok;
    qCWarning(lcInject, "SendInput inserted %u of %u key events (error %lu)",
              sent, count, GetLastError());
    return KeyboardOutput::Result::Refused;
}

// SendInput needs nothing kept open.
class WinKeyboard final : public KeyboardOutput
{
public:
    Result check() override;
    Result typeUnicode(const QString& text) override;
    Result pressPaste() override;
    Result tap(Key key, int count) override;
};

} // namespace

std::unique_ptr<KeyboardOutput> KeyboardOutput::system()
{
    return std::make_unique<WinKeyboard>();
}

// No permission is needed, and a refusal shows only when typing.
KeyboardOutput::Result WinKeyboard::check()
{
    return Result::Ok;
}

KeyboardOutput::Result WinKeyboard::typeUnicode(const QString& text)
{
    const int n = int(text.size());
    if (n <= 0)
        return Result::Ok;

    // One key-down + key-up per UTF-16 code unit; surrogate pairs are sent as
    // two consecutive KEYEVENTF_UNICODE events, which Windows recombines.
    std::vector<INPUT> events;
    events.reserve(size_t(n) * 2);
    for (int i = 0; i < n; ++i) {
        INPUT down{};
        down.type       = INPUT_KEYBOARD;
        down.ki.wScan   = WORD(text.at(i).unicode());
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        events.push_back(down);

        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        events.push_back(up);
    }
    return sendInput(events.data(), UINT(events.size()));
}

KeyboardOutput::Result WinKeyboard::tap(Key key, int count)
{
    const WORD vk = (key == Key::Backspace) ? VK_BACK : VK_LEFT;
    std::vector<INPUT> events;
    events.reserve(size_t(count) * 2);
    for (int i = 0; i < count; ++i) {
        INPUT down{};
        down.type   = INPUT_KEYBOARD;
        down.ki.wVk = vk;
        events.push_back(down);

        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
        events.push_back(up);
    }
    return sendInput(events.data(), UINT(events.size()));
}

KeyboardOutput::Result WinKeyboard::pressPaste()
{
    INPUT in[4] = {};
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_CONTROL;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = 'V';
    in[2].type = INPUT_KEYBOARD; in[2].ki.wVk = 'V';        in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD; in[3].ki.wVk = VK_CONTROL; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    return sendInput(in, 4);
}
