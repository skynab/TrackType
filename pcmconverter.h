#pragma once

#include <QByteArray>
#include <vector>

#include "pcmformat.h"

// ─────────────────────────────────────────────────────────────────────────────
//  PcmConverter — turns PCM in a capture device's own format into the
//  pipeline format (pcmformat.h): mono / 16 kHz / signed 16-bit little-endian.
//
//  AudioCapture asks the device for the STT format directly, which most
//  backends provide (WASAPI, PulseAudio and Core Audio convert internally).
//  When a device refuses it, AudioCapture falls back to the device's preferred
//  format and runs it through this converter, so the recognizer never receives
//  audio in a format it would misread.
//
//  Channels are averaged to mono, samples are converted to 16-bit, and the
//  rate is changed with a windowed-sinc low-pass resampler, which removes
//  content above the new Nyquist frequency instead of letting it fold back
//  into the speech band.  State is kept across buffers, so converting a stream
//  in pieces gives the same samples as converting it whole.
//
//  No Qt Multimedia dependency, so it is testable headless.
// ─────────────────────────────────────────────────────────────────────────────
class PcmConverter
{
public:
    enum class SampleFormat { UInt8, Int16, Int32, Float };

    static constexpr int kOutRate = PcmFormat::kSampleRate;

    // Describe the input.  Resets all stream state.
    void configure(int inRate, int inChannels, SampleFormat format);

    // True when the input already is the STT format (convert() returns it as is).
    bool isPassthrough() const;

    // Convert the next piece of the input stream.  Any trailing partial frame
    // is held until the next call.  Resampling delays the output by a few
    // milliseconds (half the filter length).
    QByteArray convert(const QByteArray& input);

    // Forget buffered input (call between capture sessions).
    void reset();

    int inRate() const     { return m_inRate; }
    int inChannels() const { return m_inChannels; }

private:
    int bytesPerSample() const;
    float sampleAt(const char* p) const;   // one channel sample → [-1, 1]
    void buildFilter();
    float kernel(double t) const;          // filter value at t input samples

    int          m_inRate     = kOutRate;
    int          m_inChannels = 1;
    SampleFormat m_format     = SampleFormat::Int16;

    QByteArray   m_partial;    // bytes of an incomplete input frame

    // Resampler state (unused when the rate already matches).
    double             m_halfWidth = 0.0;  // filter half-length, input samples
    qint64             m_halfWidthNum = 0; // the same, rounded up, in 1/kOutRate units
    std::vector<float> m_table;            // kernel sampled every 1/kPhases input samples
    std::vector<float> m_hist;             // mono input not yet fully consumed
    // Position of the next output sample within m_hist, in units of 1/kOutRate
    // of an input sample.  Each output advances it by m_inRate.  Integer, so
    // the positions are exact and do not depend on how the input was chunked.
    qint64             m_posNum = 0;
};
