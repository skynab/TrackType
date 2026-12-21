#include "appsettings.h"

#include "languages.h"

#include <QSettings>
#include <QVariantMap>

namespace {
// QSettings keys.  These are the names existing installs already have on disk,
// so renaming one loses that preference for every user.
constexpr char kOpacity[]          = "window/opacity";
constexpr char kAlwaysOnTop[]      = "window/alwaysOnTop";
constexpr char kStartMinimized[]   = "window/startMin";
constexpr char kXMinimizesApp[]    = "window/xMinimizesApp";
constexpr char kLaunchOnStartup[]  = "window/launchOnStartup";
constexpr char kEdgeLock[]         = "window/edgeLock";
constexpr char kEdgeHide[]         = "window/edgeHide";
constexpr char kAudioFeedback[]    = "audio/enabled";
constexpr char kInputDevice[]      = "audio/inputDevice";
constexpr char kSttModel[]         = "stt/model";
constexpr char kSttLanguage[]      = "stt/language";
constexpr char kInjectionMode[]    = "inject/mode";
constexpr char kInjectPartials[]   = "inject/partials";
constexpr char kAutoFormat[]       = "inject/autoFormat";
constexpr char kHotkey[]           = "hotkey/sequence";
constexpr char kHotkeyPushToTalk[] = "hotkey/pushToTalk";
constexpr char kCommands[]         = "commands";
constexpr char kLanguage[]         = "language";
constexpr char kWindowPosition[]   = "window/pos";      // WindowState

// Which format the preferences were saved in (AppSettings::kStoreVersion):
//   none  Builds before versions.  An empty "commands" map could be a list the
//         user emptied or one never written; it loads as the built-in commands.
//   1     save() writes "commands" every time, so what is stored (even nothing)
//         is the user's list.
constexpr char kStoreVersionKey[]  = "settings/version";

// The settings file: QSettings(organization, application).  Named here rather
// than left to a default-constructed QSettings: that one uses
// organizationDomain() on macOS (com.tracktype-app.TrackType.plist instead of
// com.tracktype.TrackType.plist), so every Mac install would lose its settings.
constexpr char kStoreOrganization[] = "TrackType";
constexpr char kStoreApplication[]  = "TrackType";

// An enum stored as its int value.  Anything outside [0, last] (a hand-edited
// file, or one written by a newer build) gets `fallback`.
template <typename E>
E readEnum(const QSettings& store, const char* key, E fallback, E last)
{
    bool ok = false;
    const int v = store.value(key, int(fallback)).toInt(&ok);
    return (ok && v >= 0 && v <= int(last)) ? E(v) : fallback;
}
} // namespace

namespace {
bool hasCode(const QList<Language>& languages, const QString& code)
{
    for (const Language& l : languages) {
        if (l.code == code)
            return true;
    }
    return false;
}
} // namespace

bool AppSettings::speechLanguageSelectable(const QString& sttModel)
{
    // modelInfo() falls back to the default model for an unknown name.
    return ModelManager::modelInfo(sttModel).multilingual;
}

bool AppSettings::partialsAvailable(InjectionMode mode)
{
    // A partial is retracted with Backspace, which a clipboard paste cannot be.
    return mode == InjectionMode::Type;
}

bool AppSettings::edgeHideAvailable(EdgeLock lock)
{
    return lock != EdgeLock::None;
}

AppSettings AppSettings::normalized() const
{
    AppSettings s = *this;
    const AppSettings defaults;

    s.windowOpacity = qBound(kMinOpacity, s.windowOpacity, 1.0);

    s.sttModel = ModelManager::modelInfo(s.sttModel).name;   // known, or the default
    if (!speechLanguageSelectable(s.sttModel))
        s.sttLanguage = QStringLiteral("en");
    else if (s.sttLanguage != QLatin1String("auto") && !hasCode(Languages::speech(), s.sttLanguage))
        s.sttLanguage = defaults.sttLanguage;

    if (s.language != QLatin1String(Languages::kSourceUiLanguage)
        && !hasCode(Languages::ui(), s.language))
        s.language = QString::fromLatin1(Languages::kSourceUiLanguage);

    if (!partialsAvailable(s.injectionMode))
        s.injectPartials = false;

    if (!edgeHideAvailable(s.edgeLock))
        s.edgeHide = false;

    return s;
}

AppSettings AppSettings::load(const QSettings& store)
{
    AppSettings s;   // starts at the defaults; each value falls back to its own

    s.windowOpacity    = store.value(kOpacity,          s.windowOpacity).toDouble();
    s.alwaysOnTop      = store.value(kAlwaysOnTop,      s.alwaysOnTop).toBool();
    s.startMinimized   = store.value(kStartMinimized,   s.startMinimized).toBool();
    s.xMinimizesApp    = store.value(kXMinimizesApp,    s.xMinimizesApp).toBool();
    s.launchOnStartup  = store.value(kLaunchOnStartup,  s.launchOnStartup).toBool();
    s.edgeLock         = readEnum(store, kEdgeLock, s.edgeLock, EdgeLock::Right);
    s.edgeHide         = store.value(kEdgeHide,         s.edgeHide).toBool();
    s.audioFeedback    = store.value(kAudioFeedback,    s.audioFeedback).toBool();
    s.inputDevice      = store.value(kInputDevice,      s.inputDevice).toString();
    s.sttModel         = store.value(kSttModel,         s.sttModel).toString();
    s.sttLanguage      = store.value(kSttLanguage,      s.sttLanguage).toString();
    s.injectionMode    = readEnum(store, kInjectionMode, s.injectionMode,
                                  InjectionMode::ClipboardPaste);
    s.injectPartials   = store.value(kInjectPartials,   s.injectPartials).toBool();
    s.autoFormat       = store.value(kAutoFormat,       s.autoFormat).toBool();
    s.hotkey           = store.value(kHotkey,           s.hotkey).toString();
    s.hotkeyPushToTalk = store.value(kHotkeyPushToTalk, s.hotkeyPushToTalk).toBool();
    s.language         = store.value(kLanguage,         s.language).toString();

    // A first run (nothing saved yet) keeps the built-in commands.  From
    // version 1 a saved list is the user's even when empty: a store that drops
    // an empty map reads as no value, which then means "none" too.
    const int version = store.value(kStoreVersionKey, 0).toInt();
    const QVariantMap stored = store.value(kCommands).toMap();
    if (version >= 1 || !stored.isEmpty()) {
        s.commands.clear();
        for (auto it = stored.constBegin(); it != stored.constEnd(); ++it)
            s.commands.insert(it.key(), it.value().toString());
    }
    return s;
}

void AppSettings::save(QSettings& store) const
{
    store.setValue(kStoreVersionKey,  kStoreVersion);
    store.setValue(kOpacity,          windowOpacity);
    store.setValue(kAlwaysOnTop,      alwaysOnTop);
    store.setValue(kStartMinimized,   startMinimized);
    store.setValue(kXMinimizesApp,    xMinimizesApp);
    store.setValue(kLaunchOnStartup,  launchOnStartup);
    store.setValue(kEdgeLock,         int(edgeLock));
    store.setValue(kEdgeHide,         edgeHide);
    store.setValue(kAudioFeedback,    audioFeedback);
    store.setValue(kInputDevice,      inputDevice);
    store.setValue(kSttModel,         sttModel);
    store.setValue(kSttLanguage,      sttLanguage);
    store.setValue(kInjectionMode,    int(injectionMode));
    store.setValue(kInjectPartials,   injectPartials);
    store.setValue(kAutoFormat,       autoFormat);
    store.setValue(kHotkey,           hotkey);
    store.setValue(kHotkeyPushToTalk, hotkeyPushToTalk);
    store.setValue(kLanguage,         language);

    QVariantMap cmds;
    for (auto it = commands.constBegin(); it != commands.constEnd(); ++it)
        cmds.insert(it.key(), it.value());
    store.setValue(kCommands, cmds);
}

std::unique_ptr<QSettings> AppSettings::openStore()
{
    return std::make_unique<QSettings>(QString::fromLatin1(kStoreOrganization),
                                       QString::fromLatin1(kStoreApplication));
}

WindowState WindowState::load(const QSettings& store)
{
    WindowState w;
    const QVariant pos = store.value(kWindowPosition);
    if (pos.canConvert<QPoint>())
        w.position = pos.toPoint();
    return w;
}

void WindowState::save(QSettings& store) const
{
    if (position)
        store.setValue(kWindowPosition, *position);
    else
        store.remove(kWindowPosition);
}
