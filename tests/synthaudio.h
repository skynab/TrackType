#pragma once

#include <QByteArray>
#include <QtEndian>
#include <cmath>

#include "pcmformat.h"

// Synthetic pipeline-format audio (mono / 16 kHz / 16-bit) for the tests of
// what listens to it: a 440 Hz tone is speech, digital zeros are silence.
namespace SynthAudio {

inline constexpr double kPi = 3.14159265358979323846;   // M_PI is not standard (MSVC)

// `ms` of a 440 Hz tone (RMS ≈ 0.28, well above any speech threshold).
inline QByteArray speech(int ms)
{
    const int n = int(PcmFormat::bytesForMs(ms) / PcmFormat::kBytesPerSample);
    QByteArray pcm(n * PcmFormat::kBytesPerSample, Qt::Uninitialized);
    for (int i = 0; i < n; ++i) {
        const double v = 0.4 * std::sin(2.0 * kPi * 440.0 * i / PcmFormat::kSampleRate);
        qToLittleEndian<qint16>(qint16(v * 32767), pcm.data() + i * PcmFormat::kBytesPerSample);
    }
    return pcm;
}

// `ms` of digital silence.
inline QByteArray silence(int ms)
{
    return QByteArray(int(PcmFormat::bytesForMs(ms)), '\0');
}

} // namespace SynthAudio
