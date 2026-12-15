// GlobalHotkey on Windows: RegisterHotKey, reported as WM_HOTKEY.
#include "globalhotkey.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {

constexpr int kHotkeyId = 1;   // one hotkey per app; WM_HOTKEY carries the id

UINT qtKeyToVk(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return UINT('A' + (key - Qt::Key_A));
    if (key >= Qt::Key_0 && key <= Qt::Key_9) return UINT('0' + (key - Qt::Key_0));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) return UINT(VK_F1 + (key - Qt::Key_F1));
    switch (key) {
        case Qt::Key_Space:  return VK_SPACE;
        case Qt::Key_Escape: return VK_ESCAPE;
        case Qt::Key_Tab:    return VK_TAB;
        default: return 0;
    }
}

} // namespace

// A hotkey RegisterHotKey accepted; watches the app's messages for WM_HOTKEY.
struct GlobalHotkey::Native : QAbstractNativeEventFilter
{
    explicit Native(GlobalHotkey* owner) : owner(owner)
    {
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
                // RegisterHotKey reports only the press; emit both so toggle works
                // and push-to-talk at least starts (see globalhotkey.h).
                emit owner->pressed();
                emit owner->released();
            }
        }
        return false;
    }

    GlobalHotkey* owner;
};

void GlobalHotkey::NativeDeleter::operator()(Native* native) const { delete native; }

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

    return NativePtr(new Native(this));
}
