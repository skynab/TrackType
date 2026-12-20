#include "statusdisplay.h"

#include "theme.h"

StatusDisplay StatusDisplay::of(AppController::Status status, const QString& error)
{
    if (!error.isEmpty())
        return { Theme::Danger, error };

    using Status = AppController::Status;
    switch (status) {
    case Status::Starting:     return { Theme::Accent,             tr("Starting speech recognition…") };
    case Status::Downloading:  return { Theme::Accent,             tr("Downloading speech model…") };
    case Status::Loading:      return { Theme::Accent,             tr("Loading speech model…") };
    case Status::NoModel:      return { Theme::Danger,             tr("No speech model") };
    case Status::Ready:        return { Theme::StatusIdle,         tr("Ready to dictate") };
    case Status::Listening:    return { Theme::StatusListening,    tr("Listening") };
    case Status::Transcribing: return { Theme::StatusTranscribing, tr("Transcribing…") };
    case Status::Injecting:    return { Theme::Accent,             tr("Injecting…") };
    case Status::Paused:       return { Theme::StatusPaused,       tr("Paused (engine warm)") };
    }
    return { Theme::StatusIdle, QString() };
}
