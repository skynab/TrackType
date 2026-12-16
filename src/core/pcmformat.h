#pragma once

#include <QByteArray>
#include <QtEndian>
#include <QtGlobal>
#include <cmath>

// The one audio format the dictation pipeline works in, from capture to
// recognition: mono, 16 kHz, signed 16-bit little-endian PCM (what whisper
// expects).  AudioCapture delivers it, PcmConverter produces it from whatever
// a device gives, SpeechDetector frames it, and the STT engine consumes it.
namespace PcmFormat {

inline constexpr int kSampleRate     = 16000;
inline constexpr int kChannelCount   = 1;
inline constexpr int kBytesPerSample = 2;
inline constexpr int kBytesPerMs     = kSampleRate * kChannelCount * kBytesPerSample / 1000;  // 32

constexpr qint64 bytesForMs(qint64 ms)    { return ms * kBytesPerMs; }
constexpr qint64 msForBytes(qint64 bytes) { return bytes / kBytesPerMs; }

// Sample `i` of the PCM at `pcm`, scaled to [-1, 1).
inline float sampleAt(const char* pcm, qsizetype i)
{
    return qFromLittleEndian<qint16>(pcm + i * kBytesPerSample) / 32768.0f;
}

// Root-mean-square level of `samples` samples at `pcm`, in [0, 1]; 0 for none.
inline double rms(const char* pcm, qsizetype samples)
{
    double sumsq = 0.0;
    for (qsizetype i = 0; i < samples; ++i) {
        const double v = sampleAt(pcm, i);
        sumsq += v * v;
    }
    return samples > 0 ? std::sqrt(sumsq / double(samples)) : 0.0;
}

// The same for a whole buffer.
inline double rms(const QByteArray& pcm)
{
    return rms(pcm.constData(), pcm.size() / kBytesPerSample);
}

} // namespace PcmFormat
