// GlobalHotkey on macOS: Carbon RegisterEventHotKey (true press + release).
#include "globalhotkey.h"

#import <Carbon/Carbon.h>

namespace {

constexpr uint32_t kUnmapped = 0xFFFFFFFFu;

uint32_t qtKeyToMacVk(int key)
{
    // Positional virtual keycodes (Carbon kVK_ANSI_*).
    static const int letters[26] = {
        0,11,8,2,14,3,5,4,34,38,40,37,46,45,31,35,12,15,1,17,32,9,13,7,16,6 };
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return uint32_t(letters[key - Qt::Key_A]);
    static const int digits[10] = {29,18,19,20,21,23,22,26,28,25};
    if (key >= Qt::Key_0 && key <= Qt::Key_9) return uint32_t(digits[key - Qt::Key_0]);
    if (key == Qt::Key_Space) return 49;
    return kUnmapped;
}

} // namespace

// A Carbon hotkey and the event handler that receives it (on the main run loop).
struct GlobalHotkey::Native
{
    explicit Native(GlobalHotkey* owner) : owner(owner) {}

    ~Native()
    {
        if (ref)     UnregisterEventHotKey(ref);
        if (handler) RemoveEventHandler(handler);
    }

    static OSStatus onHotkey(EventHandlerCallRef, EventRef event, void* userData)
    {
        GlobalHotkey* o = static_cast<Native*>(userData)->owner;
        if (GetEventKind(event) == kEventHotKeyPressed) emit o->pressed();
        else                                            emit o->released();
        return noErr;
    }

    GlobalHotkey* const owner;
    EventHotKeyRef  ref     = nullptr;
    EventHandlerRef handler = nullptr;
};

void GlobalHotkey::NativeDeleter::operator()(Native* native) const { delete native; }

GlobalHotkey::NativePtr GlobalHotkey::registerNative(int key, int mods)
{
    const uint32_t vk = qtKeyToMacVk(key);
    if (vk == kUnmapped)
        return nullptr;
    UInt32 m = 0;
    if (mods & Qt::ControlModifier) m |= controlKey;
    if (mods & Qt::AltModifier)     m |= optionKey;
    if (mods & Qt::ShiftModifier)   m |= shiftKey;
    if (mods & Qt::MetaModifier)    m |= cmdKey;

    NativePtr native(new Native(this));
    const EventTypeSpec types[2] = {
        { kEventClassKeyboard, kEventHotKeyPressed },
        { kEventClassKeyboard, kEventHotKeyReleased },
    };
    InstallEventHandler(GetApplicationEventTarget(),
                        NewEventHandlerUPP(&Native::onHotkey),
                        2, types, native.get(), &native->handler);

    static UInt32 nextId = 1;
    EventHotKeyID id;
    id.signature = 'ttHK';
    id.id        = nextId++;
    if (RegisterEventHotKey(vk, m, id, GetApplicationEventTarget(), 0, &native->ref) != noErr)
        return nullptr;   // the destructor removes the handler
    return native;
}
