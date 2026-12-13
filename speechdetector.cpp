#include "speechdetector.h"

#include <QtEndian>
#include <algorithm>
#include <cmath>

namespace {
float frameRms(const char* p)
{
    constexpr int n = SpeechDetector::kFrameBytes / 2;
    double sumsq = 0.0;
    for (int i = 0; i < n; ++i) {
        const double v = qFromLittleEndian<qint16>(p + 2 * i) / 32768.0;
        sumsq += v * v;
    }
    return float(std::sqrt(sumsq / n));
}
} // namespace

float SpeechDetector::threshold() const
{
    if (int(m_history.size()) < kMinHistoryFrames)
        return kDefaultThreshold;
    const float floor = *std::min_element(m_history.begin(), m_history.end());
    return std::clamp(floor * kNoiseRatio, kMinThreshold, kMaxThreshold);
}

QList<SpeechDetector::Frame> SpeechDetector::push(const QByteArray& pcm)
{
    QByteArray data = m_partial;
    data.append(pcm);
    const int frames = int(data.size() / kFrameBytes);
    m_partial = data.mid(frames * kFrameBytes);

    QList<Frame> out;
    out.reserve(frames);
    for (int f = 0; f < frames; ++f) {
        const char* p = data.constData() + f * kFrameBytes;
        const float rms = frameRms(p);
        // Classify against the history so far, then add this frame to it.
        out.append({ QByteArray(p, kFrameBytes), rms >= threshold(), rms });
        // Digital silence (a driver starting up, a muted mic) says nothing
        // about the room's noise, so it must not drag the floor to zero.
        if (rms < kDigitalSilence)
            continue;
        if (int(m_history.size()) < kHistoryFrames) {
            m_history.push_back(rms);
        } else {
            m_history[size_t(m_next)] = rms;
            m_next = (m_next + 1) % kHistoryFrames;
        }
    }
    return out;
}

void SpeechDetector::reset()
{
    m_partial.clear();
    m_history.clear();
    m_next = 0;
}
