#include "utterancesegmenter.h"

#include "pcmformat.h"

#include <QtGlobal>
#include <utility>

UtteranceSegmenter::UtteranceSegmenter(Handlers handlers)
    : m_handlers(std::move(handlers))
{
}

int UtteranceSegmenter::utteranceMs() const
{
    return int(PcmFormat::msForBytes(m_utter.size()));
}

void UtteranceSegmenter::push(const QByteArray& pcm)
{
    for (const SpeechDetector::Frame& frame : m_detector.push(pcm))
        pushFrame(frame);
}

void UtteranceSegmenter::pushFrame(const SpeechDetector::Frame& frame)
{
    constexpr int durMs = SpeechDetector::kFrameMs;

    if (frame.speech) {
        if (!m_inSpeech) {
            m_utter = m_preRoll;   // start with the lead-in
            m_preRoll.clear();
        }
        m_inSpeech  = true;
        m_silenceMs = 0;
        m_voicedMs += durMs;
        m_utter.append(frame.pcm);
        m_msSincePartial += durMs;

        if (m_msSincePartial >= m_partialIntervalMs
            && (!m_handlers.partialAllowed || m_handlers.partialAllowed())) {
            const int costMs = m_handlers.partial ? m_handlers.partial(m_utter) : 0;
            m_msSincePartial = 0;
            m_partialIntervalMs = qBound(kPartialIntervalMs, 2 * costMs, kMaxPartialIntervalMs);
        }
        if (utteranceMs() >= kMaxUtteranceMs)
            finalizeUtterance();
    } else if (m_inSpeech) {
        // Keep a little trailing silence — it helps the recognizer close the
        // segment.
        m_utter.append(frame.pcm);
        m_silenceMs += durMs;
        if (m_silenceMs >= kFinalizeSilenceMs)
            finalizeUtterance();
    } else {
        // Idle: keep the most recent audio as the next utterance's lead-in.
        m_preRoll.append(frame.pcm);
        const int maxBytes = int(PcmFormat::bytesForMs(kPreRollMs));
        if (m_preRoll.size() > maxBytes)
            m_preRoll.remove(0, int(m_preRoll.size()) - maxBytes);
    }
}

void UtteranceSegmenter::finalizeUtterance()
{
    if (utteranceMs() >= kMinUtteranceMs && m_voicedMs >= kMinVoicedMs && m_handlers.final)
        m_handlers.final(m_utter, m_voicedMs);
    discardUtterance();
}

void UtteranceSegmenter::endSession()
{
    if (m_inSpeech)
        finalizeUtterance();
    discardUtterance();
    m_preRoll.clear();             // audio from before this session ended
    m_detector.discardPending();   // keeps the noise history: same room
}

void UtteranceSegmenter::discardUtterance()
{
    m_utter.clear();
    m_inSpeech       = false;
    m_silenceMs      = 0;
    m_voicedMs       = 0;
    m_msSincePartial = 0;
}
