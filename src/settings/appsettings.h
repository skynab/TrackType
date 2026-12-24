#pragma once

#include <QMap>
#include <QPoint>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>

#include "modelcatalog.h"
#include "textsink.h"            // InjectionMode
#include "transcriptprocessor.h"

QT_BEGIN_NAMESPACE
class QSettings;
QT_END_NAMESPACE

enum class EdgeLock { None, Left, Right };

// Every user preference, with its default.  load() and save() here and in
// WindowState are the only code that knows the QSettings keys, and openStore()
// the only code that knows which file they live in, so the stored format is
// defined in one place.  A new preference is a member here and its key in
// eachPreference() (appsettings.cpp), which load() and save() both use; a new
// enum also needs its lastOf() there.
//
// Pure data plus QSettings, no GUI, so it is testable headless.
struct AppSettings {
    // Window
    double windowOpacity   = 1.0;
    bool   alwaysOnTop     = true;
    bool   startMinimized  = false;
    bool   xMinimizesApp   = false;
    bool   launchOnStartup = false;

    // Ask GitHub once a day whether there is a newer version.
    bool checkForUpdates = true;

    // Keep the last texts dictated, on this computer (TranscriptHistory).
    bool keepHistory = false;

    // Audio feedback
    bool audioFeedback = false;

    // Capture microphone: persisted AudioCapture device id ("" = system default)
    QString inputDevice;

    // Speech-to-text: model file (ModelInfo::name) and recognition language
    // (whisper code such as "en"/"fr", or "auto").  They are what the user
    // chose: while the model's file is missing, AppController uses another.
    QString sttModel    = ModelCatalog::defaultModelName();
    QString sttLanguage = "en";
    // Names and terms the recognizer should expect, spelled as here.
    QStringList vocabulary;

    // Text injection of recognized speech.
    InjectionMode injectionMode = InjectionMode::Type;
    bool injectPartials = false;   // type live partials (Type mode) vs. only finals
    bool autoFormat     = true;    // auto spacing + sentence capitalization

    // Global dictation hotkey.
    QString hotkey;                // e.g. "Ctrl+Alt+D" ("" = none)
    bool    hotkeyPushToTalk = false;  // hold-to-talk vs. press-to-toggle

    // Voice commands: spoken phrase → output text (the "{|}" marker positions the
    // caret).  Starts as the built-in commands; the user may remove them all.
    QMap<QString, QString> commands = TranscriptProcessor::defaultCommands();
    // Also inside a sentence, not only said on their own.  Off by default: "a
    // long period of time" could then not be dictated.
    bool inlineCommands = false;

    // Language (ISO code: "en", "fr", "es", "zh_CN", "ja", "ko", …)
    QString language = "en";

    // Edge lock / hide
    EdgeLock edgeLock = EdgeLock::None;
    bool     edgeHide = false;

    // The rules that tie preferences together and keep each in range, in one
    // place.  Every settings value the app acts on has been through this:
    //   * opacity within [kMinOpacity, 1] (0 would make the window invisible);
    //   * some model, else the default.  One that `models` does not have is
    //     kept: the user's own file may come back;
    //   * an English-only model decodes English, whatever the language says;
    //   * a speech language whisper knows ("auto" or a code), else "en";
    //   * a UI language there is a translation for, else English;
    //   * live partials only when typing keystrokes: a partial is retracted
    //     with Backspace, which a clipboard paste cannot be;
    //   * vocabulary terms trimmed, each once, none empty;
    //   * commands inside a sentence only with auto-format, which fits them in;
    //   * sliding off screen only when locked to an edge.
    AppSettings normalized(const ModelCatalog& models) const;

    // The rules above that tie one preference to another, for normalized()
    // and for the Settings dialog, which disables what they would undo:
    //   * the speech language counts only with a multilingual model (or one
    //     `models` does not have, which may be);
    static bool speechLanguageSelectable(const ModelCatalog& models, const QString& sttModel);
    //   * live partials only when typing keystrokes;
    static bool partialsAvailable(InjectionMode mode);
    //   * commands inside a sentence only with auto-format;
    static bool inlineCommandsAvailable(bool autoFormat);
    //   * sliding off screen only when locked to an edge.
    static bool edgeHideAvailable(EdgeLock lock);

    static constexpr double kMinOpacity = 0.2;   // the Settings slider's minimum

    // Read every preference from `store`, as the version that wrote it meant
    // it (kStoreVersion).  A missing value, or one that cannot be read as its
    // type, gets the default above.  Combinations and ranges are left as
    // stored: normalized() applies those rules.
    static AppSettings load(const QSettings& store);

    // Whether `store` is a new user's: no build has saved anything there.
    static bool isNew(const QSettings& store);

    // Write every preference to `store`, and kStoreVersion with them.
    void save(QSettings& store) const;

    // The version of the stored format save() writes.  A file without one was
    // written by a build from before versions; load() reads each version the
    // way it was meant, so a change of meaning (or a renamed key) bumps this
    // and adds a case there, and existing settings carry over.
    static constexpr int kStoreVersion = 2;

    // The user's settings file, the one existing installs already have.
    static std::unique_ptr<QSettings> openStore();
};

// Window state the app saves as it changes rather than through the Settings
// dialog.  Kept apart from AppSettings so saving it never writes preferences.
struct WindowState {
    std::optional<QPoint> position;   // top-left; none until the window is first moved

    static WindowState load(const QSettings& store);
    void save(QSettings& store) const;
};
