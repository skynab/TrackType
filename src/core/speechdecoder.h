#pragma once

#include <QString>
#include <optional>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────────
//  SpeechDecoder — one loaded speech model: audio in, text out.  The calls
//  RecognitionSession makes for each utterance, and nothing else (no threads,
//  no session state).
//
//  WhisperDecoder (whisper.cpp) is the real one; tests use a fake that
//  records what it was asked and answers on demand.
//
//  Samples are mono / 16 kHz floats in [-1, 1] (pcmformat.h, converted).
//  Calls may block for a long time (a whole decode); the caller runs them off
//  the UI thread.
// ─────────────────────────────────────────────────────────────────────────────
class SpeechDecoder
{
public:
    virtual ~SpeechDecoder() = default;

    // Whether the model knows languages besides English.  An English-only
    // model always decodes "en", whatever is asked.
    virtual bool isMultilingual() const = 0;

    struct Detection
    {
        QString language;            // a whisper language code; empty: failed
        float   probability = 0.0f;  // the model's confidence in it, [0, 1]
    };

    // The most likely language of `samples`.
    virtual Detection detectLanguage(const std::vector<float>& samples) = 0;

    struct Request
    {
        QString language = QStringLiteral("auto");   // a code, or "auto": detect
        QString prompt;          // text to go by: terms, earlier text; empty: none
        int     beamSize = 1;    // 1: greedy (fast); more: beam search
        bool    preview  = false;   // a quick, single-segment partial
    };

    // The text spoken in `samples` (empty when there was none), or nullopt if
    // decoding failed.
    virtual std::optional<QString> transcribe(const std::vector<float>& samples,
                                              const Request& request) = 0;
};
