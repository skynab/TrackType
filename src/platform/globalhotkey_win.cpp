// GlobalHotkey on Windows: RegisterHotKey, reported as WM_HOTKEY.  That tells
// only of the press, so the release is found by watching the key afterwards.
#include "globalhotkey.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QTimer>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {

constexpr int kHotkeyId = 1;   // one hotkey per app; WM_HOTKEY carries the id

// How often a held hotkey is checked for its release: well under what a user
// notices, and a handful of cheap calls per second while it is held.
constexpr int kReleasePollMs = 20;

// The virtual-key code for a Qt key, or 0 if there is none.
UINT qtKeyToVk(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return UINT('A' + (key - Qt::Key_A));
    if (key >= Qt::Key_0 && key <= Qt::Key_9) return UINT('0' + (key - Qt::Key_0));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) return UINT(VK_F1 + (key - Qt::Key_F1));
    switch (key) {
        case Qt::Key_Space:      return VK_SPACE;
        case Qt::Key_Escape:     return VK_ESCAPE;
        case Qt::Key_Tab:        return VK_TAB;
        case Qt::Key_Return:
        case Qt::Key_Enter:      return VK_RETURN;
        case Qt::Key_Backspace:  return VK_BACK;
        case Qt::Key_Insert:     return VK_INSERT;
        case Qt::Key_Delete:     return VK_DELETE;
        case Qt::Key_Home:       return VK_HOME;
        case Qt::Key_End:        return VK_END;
        case Qt::Key_PageUp:     return VK_PRIOR;
        case Qt::Key_PageDown:   return VK_NEXT;
        case Qt::Key_Left:       return VK_LEFT;
        case Qt::Key_Up:         return VK_UP;
        case Qt::Key_Right:      return VK_RIGHT;
        case Qt::Key_Down:       return VK_DOWN;
        case Qt::Key_Pause:      return VK_PAUSE;
        case Qt::Key_ScrollLock: return VK_SCROLL;
        default: break;
    }
    // Punctuation: the key that types it on the current keyboard layout.
    if (key > 0x20 && key <= 0x7E) {
        const SHORT scan = VkKeyScanW(wchar_t(key));
        if (scan != -1)
            return UINT(scan & 0xFF);
    }
    return 0;
}

} // namespace

// A hotkey RegisterHotKey accepted; watches the app's messages for WM_HOTKEY,
// then the key itself (GetAsyncKeyState, which sees it whichever app has the
// focus) until it is let go.
struct GlobalHotkey::Native : QAbstractNativeEventFilter
{
    Native(GlobalHotkey* owner, UINT vk) : owner(owner), vk(vk)
    {
        releasePoll.setInterval(kReleasePollMs);
        releasePoll.callOnTimeout(owner, [this]{
            if (!(GetAsyncKeyState(int(this->vk)) & 0x8000))
                release();
        });
        qApp->installNativeEventFilter(this);
    }

    ~Native() override
    {
        UnregisterHotKey(nullptr, kHotkeyId);
        qApp->removeNativeEventFilter(this);
    }

    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override
    {
        if (type == "windows_generic_MSG") {
            const MSG* msg = static_cast<MSG*>(message);
            if (msg->message == WM_HOTKEY && int(msg->wParam) == kHotkeyId) {
                // MOD_NOREPEAT: no WM_HOTKEY while held, so a press while one
                // is still watched means its release was missed.  Report it.
                if (releasePoll.isActive())
                    release();
                emit owner->pressed();
                releasePoll.start();
            }
        }
        return false;
    }

    void release()
    {
        releasePoll.stop();
        emit owner->released();
    }

    GlobalHotkey* owner;
    UINT          vk;            // the key to watch for its release
    QTimer        releasePoll;   // runs while the hotkey is held
};

void GlobalHotkey::NativeDeleter::operator()(Native* native) const { delete native; }

bool GlobalHotkey::mapsKey(int key)
{
    return qtKeyToVk(key) != 0;
}

GlobalHotkey::NativePtr GlobalHotkey::registerNative(int key, int mods)
{
    const UINT vk = qtKeyToVk(key);
    if (!vk)
        return nullptr;
    UINT m = MOD_NOREPEAT;
    if (mods & Qt::ControlModifier) m |= MOD_CONTROL;
    if (mods & Qt::AltModifier)     m |= MOD_ALT;
    if (mods & Qt::ShiftModifier)   m |= MOD_SHIFT;
    if (mods & Qt::MetaModifier)    m |= MOD_WIN;
    if (!RegisterHotKey(nullptr, kHotkeyId, m, vk))
        return nullptr;

    return NativePtr(new Native(this, vk));
}
