#pragma once

#include <QString>
#include <memory>

#include "speechdecoder.h"

struct whisper_context;

// ─────────────────────────────────────────────────────────────────────────────
//  WhisperDecoder — a whisper.cpp model behind SpeechDecoder: the blocking
//  whisper calls and nothing else.  It uses the
//  GPU where the build and the computer have one (Metal, Vulkan), else the CPU,
//  with up to 8 threads for each call.
//  What to decode and when is RecognitionSession's.
// ─────────────────────────────────────────────────────────────────────────────
class WhisperDecoder final : public SpeechDecoder
{
public:
    // The ggml model file at `path`, or nullptr if it cannot be loaded.
    static std::unique_ptr<WhisperDecoder> load(const QString& path);
    ~WhisperDecoder() override;

    // Whether there is a GPU fast enough for the Large model.  The first call
    // asks the graphics drivers.
    static bool hasFastGpu();

    WhisperDecoder(const WhisperDecoder&) = delete;
    WhisperDecoder& operator=(const WhisperDecoder&) = delete;

    bool isMultilingual() const override;
    Detection detectLanguage(const std::vector<float>& samples) override;
    // Captions whisper writes for non-speech sounds ("(clapping)") are dropped.
    std::optional<QString> transcribe(const std::vector<float>& samples,
                                      const Request& request) override;

private:
    explicit WhisperDecoder(whisper_context* ctx) : m_ctx(ctx) {}

    whisper_context* m_ctx;   // owned
};
