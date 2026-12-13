#pragma once

#include <QMap>
#include <QString>

#include "modelmanager.h"
#include "transcriptprocessor.h"

QT_BEGIN_NAMESPACE
class QSettings;
QT_END_NAMESPACE

enum class EdgeLock { None, Left, Right };

// How recognized text is injected into the focused window.
enum class InjectionMode { Type, ClipboardPaste };

// Every user preference, with its default.  load() and save() are the only code
// that knows the QSettings keys, so the stored format is defined in one place.
// (The window position is saved on its own, by MainWindow, whenever it moves.)
//
// Pure data plus QSettings, no GUI, so it is testable headless.
struct AppSettings {
    // Window
    double windowOpacity   = 1.0;
    bool   alwaysOnTop     = true;
    bool   startMinimized  = false;
    bool   xMinimizesApp   = false;
    bool   launchOnStartup = false;

    // Audio feedback
    bool audioFeedback = false;

    // Capture microphone: persisted AudioCapture device id ("" = system default)
    QString inputDevice;

    // Speech-to-text: model file (catalog key) and recognition language
    // (whisper code such as "en"/"fr", or "auto").
    QString sttModel    = ModelManager::defaultModelName();
    QString sttLanguage = "en";

    // Text injection of recognized speech.
    InjectionMode injectionMode = InjectionMode::Type;
    bool injectPartials = false;   // type live partials (Type mode) vs. only finals
    bool autoFormat     = true;    // auto spacing + sentence capitalization

    // Global dictation hotkey.
    QString hotkey;                // e.g. "Ctrl+Alt+D" ("" = none)
    bool    hotkeyPushToTalk = false;  // hold-to-talk vs. press-to-toggle

    // Voice commands: spoken phrase → output text (the "{|}" marker positions the
    // caret).  An empty stored map loads as these built-in defaults.
    QMap<QString, QString> commands = TranscriptProcessor::defaultCommands();

    // Language (ISO code: "en", "fr", "es", "zh_CN", "ja", "ko", …)
    QString language = "en";

    // Edge lock / hide
    EdgeLock edgeLock = EdgeLock::None;
    bool     edgeHide = false;

    // Read every preference from `store`.  A missing or invalid value gets the
    // default above.
    static AppSettings load(const QSettings& store);

    // Write every preference to `store`.
    void save(QSettings& store) const;
};
