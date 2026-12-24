#pragma once

#include <QLoggingCategory>

// ─────────────────────────────────────────────────────────────────────────────
//  TrackType's logging categories, one per area, so a log can be narrowed to
//  the part being looked at.  Every log line goes through one of them (qCInfo,
//  qCWarning, ...), never plain qWarning.
//
//  Each is on from the level noted, which keeps the default output short.
//  More is a QT_LOGGING_RULES away (BUILD.md, "Logs"):
//
//      QT_LOGGING_RULES="tracktype.*.debug=true"       everything of ours
//      QT_LOGGING_RULES="tracktype.audio.debug=true"   one area
//      QT_LOGGING_RULES="tracktype.whisper.info=true"  whisper.cpp's own output
// ─────────────────────────────────────────────────────────────────────────────
Q_DECLARE_LOGGING_CATEGORY(lcAudio)        // tracktype.audio       info: the microphone, its format
Q_DECLARE_LOGGING_CATEGORY(lcStt)          // tracktype.stt         info: models loading, decoding, keeping up
Q_DECLARE_LOGGING_CATEGORY(lcWhisper)      // tracktype.whisper     warning: whisper.cpp / ggml's own messages
Q_DECLARE_LOGGING_CATEGORY(lcTranscript)   // tracktype.transcript  warning: what was dictated (private: off)
Q_DECLARE_LOGGING_CATEGORY(lcModels)       // tracktype.models      info: model files found, downloaded, refused
Q_DECLARE_LOGGING_CATEGORY(lcHotkey)       // tracktype.hotkey      info: the global hotkey's registration
Q_DECLARE_LOGGING_CATEGORY(lcLogin)        // tracktype.login       info: launching at login
Q_DECLARE_LOGGING_CATEGORY(lcInject)       // tracktype.inject      info: typing into other apps
Q_DECLARE_LOGGING_CATEGORY(lcPortal)       // tracktype.portal      info: Wayland desktops' portals (hotkey, typing)
Q_DECLARE_LOGGING_CATEGORY(lcUpdate)       // tracktype.update      info: checks for a newer version
Q_DECLARE_LOGGING_CATEGORY(lcUi)           // tracktype.ui          info: style sheets, translations
