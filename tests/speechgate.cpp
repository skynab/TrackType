#include "speechgate.h"

#include "whisper.h"

#include <algorithm>

std::unique_ptr<SpeechGate> SpeechGate::load(const QString& path)
{
    whisper_vad_context_params params = whisper_vad_default_context_params();
    params.n_threads = 1;   // a small model: more threads only cost
    whisper_vad_context* ctx =
        whisper_vad_init_from_file_with_params(path.toUtf8().constData(), params);
    return ctx ? std::unique_ptr<SpeechGate>(new SpeechGate(ctx)) : nullptr;
}

SpeechGate::~SpeechGate()
{
    whisper_vad_free(m_ctx);
}

float SpeechGate::speechProbability(const std::vector<float>& samples)
{
    if (samples.empty())
        return 0.0f;
    if (!whisper_vad_detect_speech(m_ctx, samples.data(), int(samples.size())))
        return 1.0f;
    const float* probs = whisper_vad_probs(m_ctx);
    return *std::max_element(probs, probs + whisper_vad_n_probs(m_ctx));
}
