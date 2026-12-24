#include "appsettings.h"

#include "languages.h"

#include <QSettings>
#include <QVariantMap>

#include <type_traits>

namespace {
// QSettings keys.  These are the names existing installs already have on disk,
// so renaming one loses that preference for every user.
constexpr char kOpacity[]          = "window/opacity";
constexpr char kAlwaysOnTop[]      = "window/alwaysOnTop";
constexpr char kStartMinimized[]   = "window/startMin";
constexpr char kXMinimizesApp[]    = "window/xMinimizesApp";
constexpr char kLaunchOnStartup[]  = "window/launchOnStartup";
constexpr char kCheckForUpdates[]  = "update/check";
constexpr char kKeepHistory[]      = "history/keep";
constexpr char kEdgeLock[]         = "window/edgeLock";
constexpr char kEdgeHide[]         = "window/edgeHide";
constexpr char kAudioFeedback[]    = "audio/enabled";
constexpr char kInputDevice[]      = "audio/inputDevice";
constexpr char kSttModel[]         = "stt/model";
constexpr char kSttLanguage[]      = "stt/language";
constexpr char kVocabulary[]       = "stt/vocabulary";
constexpr char kInjectionMode[]    = "inject/mode";
constexpr char kInjectPartials[]   = "inject/partials";
constexpr char kAutoFormat[]       = "inject/autoFormat";
constexpr char kHotkey[]           = "hotkey/sequence";
constexpr char kHotkeyPushToTalk[] = "hotkey/pushToTalk";
constexpr char kCommands[]         = "commands";
constexpr char kInlineCommands[]   = "inject/inlineCommands";
constexpr char kLanguage[]         = "language";
constexpr char kWindowPosition[]   = "window/pos";      // WindowState

// Which format the preferences were saved in (AppSettings::kStoreVersion):
//   none  Builds before versions.  An empty "commands" map could be a list the
//         user emptied or one never written; it loads as the built-in commands.
//   1     save() writes "commands" every time, so what is stored (even nothing)
//         is the user's list.
//   2     More built-in commands.  A list saved before that still holds just the
//         old ones if the user never changed it, and loads as the new ones.
constexpr char kStoreVersionKey[]  = "settings/version";

// The built-in commands up to store version 1.
QMap<QString, QString> oldDefaultCommands()
{
    return {
        {QStringLiteral("new line"), QStringLiteral("\n")},
        {QStringLiteral("period"),   QStringLiteral(".")},
        {QStringLiteral("brackets"), QStringLiteral("[{|}]")},
    };
}

// The settings file: QSettings(organization, application).  Named here rather
// than left to a default-constructed QSettings: that one uses
// organizationDomain() on macOS (com.tracktype-app.TrackType.plist instead of
// com.tracktype.TrackType.plist), so every Mac install would lose its settings.
constexpr char kStoreOrganization[] = "TrackType";
constexpr char kStoreApplication[]  = "TrackType";

// The last value of each stored enum, for reading one back (read(), below).
constexpr EdgeLock      lastOf(EdgeLock)      { return EdgeLock::Right; }
constexpr InjectionMode lastOf(InjectionMode) { return InjectionMode::ClipboardPaste; }

// Every preference stored under a key of its own, with that key: the one list
// load() and save() both go through, so a preference is never read but not
// written, or the other way round.  (The voice commands are stored apart: an
// empty list means something different by store version.)  `visit` is called
// with (key, member).
template <typename Settings, typename Visit>
void eachPreference(Settings& s, Visit&& visit)
{
    visit(kOpacity,          s.windowOpacity);
    visit(kAlwaysOnTop,      s.alwaysOnTop);
    visit(kStartMinimized,   s.startMinimized);
    visit(kXMinimizesApp,    s.xMinimizesApp);
    visit(kLaunchOnStartup,  s.launchOnStartup);
    visit(kCheckForUpdates,  s.checkForUpdates);
    visit(kKeepHistory,      s.keepHistory);
    visit(kEdgeLock,         s.edgeLock);
    visit(kEdgeHide,         s.edgeHide);
    visit(kAudioFeedback,    s.audioFeedback);
    visit(kInputDevice,      s.inputDevice);
    visit(kSttModel,         s.sttModel);
    visit(kSttLanguage,      s.sttLanguage);
    visit(kVocabulary,       s.vocabulary);
    visit(kInjectionMode,    s.injectionMode);
    visit(kInjectPartials,   s.injectPartials);
    visit(kAutoFormat,       s.autoFormat);
    visit(kInlineCommands,   s.inlineCommands);
    visit(kHotkey,           s.hotkey);
    visit(kHotkeyPushToTalk, s.hotkeyPushToTalk);
    visit(kLanguage,         s.language);
}

// Read `key` into `value`, which holds the default: kept when the key is
// missing.  An enum is stored as its int value; anything outside [0, last]
// (a hand-edited file, or one written by a newer build) keeps the default.
template <typename T>
void read(const QSettings& store, const char* key, T& value)
{
    if constexpr (std::is_enum_v<T>) {
        bool ok = false;
        const int v = store.value(key, int(value)).toInt(&ok);
        if (ok && v >= 0 && v <= int(lastOf(value)))
            value = T(v);
    } else {
        value = store.value(key, value).template value<T>();
    }
}

template <typename T>
void write(QSettings& store, const char* key, const T& value)
{
    if constexpr (std::is_enum_v<T>)
        store.setValue(key, int(value));
    else
        store.setValue(key, value);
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

bool AppSettings::speechLanguageSelectable(const ModelCatalog& models, const QString& sttModel)
{
    const std::optional<ModelInfo> model = models.find(sttModel);
    return !model || model->multilingual;
}

bool AppSettings::partialsAvailable(InjectionMode mode)
{
    // A partial is retracted with Backspace, which a clipboard paste cannot be.
    return mode == InjectionMode::Type;
}

bool AppSettings::inlineCommandsAvailable(bool autoFormat)
{
    return autoFormat;
}

bool AppSettings::edgeHideAvailable(EdgeLock lock)
{
    return lock != EdgeLock::None;
}

AppSettings AppSettings::normalized(const ModelCatalog& models) const
{
    AppSettings s = *this;
    const AppSettings defaults;

    s.windowOpacity = qBound(kMinOpacity, s.windowOpacity, 1.0);

    if (s.sttModel.isEmpty())
        s.sttModel = defaults.sttModel;
    if (!speechLanguageSelectable(models, s.sttModel))
        s.sttLanguage = QStringLiteral("en");
    else if (s.sttLanguage != QLatin1String("auto") && !hasCode(Languages::speech(), s.sttLanguage))
        s.sttLanguage = defaults.sttLanguage;

    if (s.language != QLatin1String(Languages::kSourceUiLanguage)
        && !hasCode(Languages::ui(), s.language))
        s.language = QString::fromLatin1(Languages::kSourceUiLanguage);

    if (!partialsAvailable(s.injectionMode))
        s.injectPartials = false;

    s.vocabulary.clear();
    for (const QString& term : vocabulary) {
        const QString t = term.simplified();
        if (!t.isEmpty() && !s.vocabulary.contains(t))
            s.vocabulary << t;
    }

    if (!inlineCommandsAvailable(s.autoFormat))
        s.inlineCommands = false;

    if (!edgeHideAvailable(s.edgeLock))
        s.edgeHide = false;

    return s;
}

AppSettings AppSettings::load(const QSettings& store)
{
    AppSettings s;   // starts at the defaults; each value falls back to its own
    eachPreference(s, [&](const char* key, auto& value){ read(store, key, value); });

    // A first run (nothing saved yet) keeps the built-in commands.  From
    // version 1 a saved list is the user's even when empty: a store that drops
    // an empty map reads as no value, which then means "none" too.
    const int version = store.value(kStoreVersionKey, 0).toInt();
    const QVariantMap stored = store.value(kCommands).toMap();
    if (version >= 1 || !stored.isEmpty()) {
        s.commands.clear();
        for (auto it = stored.constBegin(); it != stored.constEnd(); ++it)
            s.commands.insert(it.key(), it.value().toString());
        if (version < 2 && s.commands == oldDefaultCommands())
            s.commands = TranscriptProcessor::defaultCommands();
    }
    return s;
}

bool AppSettings::isNew(const QSettings& store)
{
    // Builds before versions saved every preference, so any one of them will do.
    // (Not allKeys(): on macOS that has the system's own.)
    return !store.contains(kStoreVersionKey) && !store.contains(kOpacity)
        && !store.contains(kWindowPosition);
}

void AppSettings::save(QSettings& store) const
{
    store.setValue(kStoreVersionKey, kStoreVersion);
    eachPreference(*this, [&](const char* key, const auto& value){ write(store, key, value); });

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
