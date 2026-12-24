#pragma once

#include <QString>
#include <memory>
#include <vector>

struct whisper_vad_context;

// ─────────────────────────────────────────────────────────────────────────────
//  SpeechGate — whether there is a voice in an utterance, by the Silero
//  voice-activity model in the whisper.cpp sources.  For the dictation eval
//  only (TRACKTYPE_EVAL_GATE): the app does not use it.
//
//  SpeechDetector goes by loudness, so typing or a cough also starts an
//  utterance, and whisper may make up words for one.  Dropping utterances
//  without a voice should prevent that.  On synthetic clips with base.en it
//  gained nothing (no words were made up without it either) and dropped most
//  whispered one-word utterances, which whisper had recognized.  Recorded clips
//  may say otherwise.
// ─────────────────────────────────────────────────────────────────────────────
class SpeechGate
{
public:
    // The model file at `path`; nullptr if it cannot be loaded.
    static std::unique_ptr<SpeechGate> load(const QString& path);
    ~SpeechGate();

    SpeechGate(const SpeechGate&) = delete;
    SpeechGate& operator=(const SpeechGate&) = delete;

    // The highest probability of speech in any 32 ms of `samples` (mono,
    // 16 kHz, in [-1, 1]); 1 if the model fails.
    float speechProbability(const std::vector<float>& samples);

private:
    explicit SpeechGate(whisper_vad_context* ctx) : m_ctx(ctx) {}

    whisper_vad_context* m_ctx;   // owned
};
