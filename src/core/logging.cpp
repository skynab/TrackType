#include "logging.h"

Q_LOGGING_CATEGORY(lcAudio,      "tracktype.audio",      QtInfoMsg)
Q_LOGGING_CATEGORY(lcStt,        "tracktype.stt",        QtInfoMsg)
// Info would print several dozen lines of model details at every load.
Q_LOGGING_CATEGORY(lcWhisper,    "tracktype.whisper",    QtWarningMsg)
// What the user dictated is private: logged only when asked for.
Q_LOGGING_CATEGORY(lcTranscript, "tracktype.transcript", QtWarningMsg)
Q_LOGGING_CATEGORY(lcModels,     "tracktype.models",     QtInfoMsg)
Q_LOGGING_CATEGORY(lcHotkey,     "tracktype.hotkey",     QtInfoMsg)
Q_LOGGING_CATEGORY(lcLogin,      "tracktype.login",      QtInfoMsg)
Q_LOGGING_CATEGORY(lcInject,     "tracktype.inject",     QtInfoMsg)
Q_LOGGING_CATEGORY(lcPortal,     "tracktype.portal",     QtInfoMsg)
Q_LOGGING_CATEGORY(lcUpdate,     "tracktype.update",     QtInfoMsg)
Q_LOGGING_CATEGORY(lcUi,         "tracktype.ui",         QtInfoMsg)
