// GlobalHotkey on macOS: Carbon RegisterEventHotKey (true press + release).
#include "globalhotkey.h"

#import <Carbon/Carbon.h>

namespace {

constexpr uint32_t kUnmapped = 0xFFFFFFFFu;

// The Carbon virtual keycode (kVK_*) for a Qt key, or kUnmapped.  Letters,
// digits and punctuation are positional (where the key sits on a US layout).
uint32_t qtKeyToMacVk(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        static const uint32_t letters[26] = {
            kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F,
            kVK_ANSI_G, kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J, kVK_ANSI_K, kVK_ANSI_L,
            kVK_ANSI_M, kVK_ANSI_N, kVK_ANSI_O, kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R,
            kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U, kVK_ANSI_V, kVK_ANSI_W, kVK_ANSI_X,
            kVK_ANSI_Y, kVK_ANSI_Z };
        return letters[key - Qt::Key_A];
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        static const uint32_t digits[10] = {
            kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3, kVK_ANSI_4,
            kVK_ANSI_5, kVK_ANSI_6, kVK_ANSI_7, kVK_ANSI_8, kVK_ANSI_9 };
        return digits[key - Qt::Key_0];
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F20) {
        static const uint32_t fkeys[20] = {
            kVK_F1,  kVK_F2,  kVK_F3,  kVK_F4,  kVK_F5,  kVK_F6,  kVK_F7,
            kVK_F8,  kVK_F9,  kVK_F10, kVK_F11, kVK_F12, kVK_F13, kVK_F14,
            kVK_F15, kVK_F16, kVK_F17, kVK_F18, kVK_F19, kVK_F20 };
        return fkeys[key - Qt::Key_F1];
    }
    switch (key) {
        case Qt::Key_Space:        return kVK_Space;
        case Qt::Key_Escape:       return kVK_Escape;
        case Qt::Key_Tab:          return kVK_Tab;
        case Qt::Key_Return:       return kVK_Return;
        case Qt::Key_Enter:        return kVK_ANSI_KeypadEnter;
        case Qt::Key_Backspace:    return kVK_Delete;          // the key labelled "delete"
        case Qt::Key_Delete:       return kVK_ForwardDelete;
        case Qt::Key_Insert:       return kVK_Help;            // where Insert sits
        case Qt::Key_Home:         return kVK_Home;
        case Qt::Key_End:          return kVK_End;
        case Qt::Key_PageUp:       return kVK_PageUp;
        case Qt::Key_PageDown:     return kVK_PageDown;
        case Qt::Key_Left:         return kVK_LeftArrow;
        case Qt::Key_Up:           return kVK_UpArrow;
        case Qt::Key_Right:        return kVK_RightArrow;
        case Qt::Key_Down:         return kVK_DownArrow;
        case Qt::Key_Minus:        return kVK_ANSI_Minus;
        case Qt::Key_Equal:        return kVK_ANSI_Equal;
        case Qt::Key_BracketLeft:  return kVK_ANSI_LeftBracket;
        case Qt::Key_BracketRight: return kVK_ANSI_RightBracket;
        case Qt::Key_Backslash:    return kVK_ANSI_Backslash;
        case Qt::Key_Semicolon:    return kVK_ANSI_Semicolon;
        case Qt::Key_Apostrophe:   return kVK_ANSI_Quote;
        case Qt::Key_Comma:        return kVK_ANSI_Comma;
        case Qt::Key_Period:       return kVK_ANSI_Period;
        case Qt::Key_Slash:        return kVK_ANSI_Slash;
        case Qt::Key_QuoteLeft:    return kVK_ANSI_Grave;
        default:                   return kUnmapped;
    }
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

bool GlobalHotkey::mapsKey(int key)
{
    return qtKeyToMacVk(key) != kUnmapped;
}

GlobalHotkey::NativePtr GlobalHotkey::registerNative(int key, int mods)
{
    const uint32_t vk = qtKeyToMacVk(key);
    if (vk == kUnmapped)
        return nullptr;
    // Qt's ControlModifier is ⌘ on the Mac and MetaModifier is ⌃ (Qt swaps
    // them so shortcuts read the same on every OS): a hotkey recorded as ⌘⌥D
    // arrives here as Ctrl+Alt+D.
    UInt32 m = 0;
    if (mods & Qt::ControlModifier) m |= cmdKey;
    if (mods & Qt::AltModifier)     m |= optionKey;
    if (mods & Qt::ShiftModifier)   m |= shiftKey;
    if (mods & Qt::MetaModifier)    m |= controlKey;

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
