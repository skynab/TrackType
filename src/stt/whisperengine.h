#pragma once

#include "threadedsttengine.h"

// The app's recognizer: a ThreadedSttEngine whose models are whisper.cpp ggml
// files, each loaded as a WhisperDecoder.  Everything else (the worker thread,
// the backlog, stopping) is ThreadedSttEngine's, tested there with a fake
// decoder; tst_whisperengine runs this one end to end over a real model.
class WhisperSttEngine final : public ThreadedSttEngine
{
public:
    explicit WhisperSttEngine(QObject* parent = nullptr);
};
