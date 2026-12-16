#include "pcmconverter.h"

#include <QtEndian>
#include <QtGlobal>
#include <cmath>
#include <cstring>

namespace {
constexpr int    kZeroCrossings = 16;    // sinc lobes per side: sets transition sharpness
constexpr int    kPhases        = 128;   // kernel table points per input sample
constexpr double kCutoff        = 0.90;  // fraction of the lower Nyquist frequency kept
constexpr double kPi            = 3.14159265358979323846;

qint16 toInt16(double v)
{
    const double s = v * 32768.0;
    if (s >= 32767.0)
        return 32767;
    if (s <= -32768.0)
        return -32768;
    return qint16(std::lrint(s));
}

void putInt16(QByteArray& out, int index, qint16 v)
{
    qToLittleEndian<qint16>(v, out.data() + 2 * index);
}

qint64 floorDiv(qint64 a, qint64 b)
{
    const qint64 q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

qint64 ceilDiv(qint64 a, qint64 b)
{
    return -floorDiv(-a, b);
}
} // namespace

void PcmConverter::configure(int inRate, int inChannels, SampleFormat format)
{
    m_inRate     = qMax(1, inRate);
    m_inChannels = qMax(1, inChannels);
    m_format     = format;
    buildFilter();
    reset();
}

bool PcmConverter::isPassthrough() const
{
    return m_inRate == kOutRate && m_inChannels == 1 && m_format == SampleFormat::Int16;
}

void PcmConverter::reset()
{
    m_partial.clear();
    m_hist.clear();
    m_posNum = 0;
    if (m_inRate != kOutRate) {
        // Prime with silence so the first output sample lines up with the first
        // input sample and the filter has history to its left.
        const int lead = int(ceilDiv(m_halfWidthNum, kOutRate));
        m_hist.assign(size_t(lead), 0.0f);
        m_posNum = qint64(lead) * kOutRate;
    }
}

int PcmConverter::bytesPerSample() const
{
    switch (m_format) {
    case SampleFormat::UInt8: return 1;
    case SampleFormat::Int16: return 2;
    case SampleFormat::Int32: return 4;
    case SampleFormat::Float: return 4;
    }
    return 2;
}

float PcmConverter::sampleAt(const char* p) const
{
    switch (m_format) {
    case SampleFormat::UInt8:
        return (float(quint8(*p)) - 128.0f) / 128.0f;
    case SampleFormat::Int16:
        return float(qFromLittleEndian<qint16>(p)) / 32768.0f;
    case SampleFormat::Int32:
        return float(double(qFromLittleEndian<qint32>(p)) / 2147483648.0);
    case SampleFormat::Float: {
        const quint32 bits = qFromLittleEndian<quint32>(p);
        float f;
        std::memcpy(&f, &bits, sizeof f);
        return std::isfinite(f) ? f : 0.0f;
    }
    }
    return 0.0f;
}

void PcmConverter::buildFilter()
{
    m_table.clear();
    m_halfWidth = 0.0;
    m_halfWidthNum = 0;
    if (m_inRate == kOutRate)
        return;

    // Cutoff as a fraction of the input Nyquist frequency: just below the
    // output's Nyquist when downsampling, below the input's own when upsampling.
    const double c = kCutoff * qMin(1.0, double(kOutRate) / m_inRate);
    m_halfWidth = kZeroCrossings / c;
    m_halfWidthNum = qint64(std::ceil(m_halfWidth * kOutRate));

    // h(t) = c·sinc(c·t)·blackman(t / halfWidth), t in input samples, t ≥ 0.
    const int n = int(std::ceil(m_halfWidth * kPhases)) + 2;
    m_table.assign(size_t(n), 0.0f);
    for (int i = 0; i < n; ++i) {
        const double t = double(i) / kPhases;
        if (t >= m_halfWidth)
            break;
        const double x    = c * t;
        const double sinc = (x == 0.0) ? 1.0 : std::sin(kPi * x) / (kPi * x);
        const double w    = t / m_halfWidth;
        const double win  = 0.42 + 0.5 * std::cos(kPi * w) + 0.08 * std::cos(2.0 * kPi * w);
        m_table[size_t(i)] = float(c * sinc * win);
    }
}

float PcmConverter::kernel(double t) const
{
    const double a = std::fabs(t) * kPhases;
    const int    i = int(a);
    if (i + 1 >= int(m_table.size()))
        return 0.0f;
    const float frac = float(a - i);
    return m_table[size_t(i)] + (m_table[size_t(i) + 1] - m_table[size_t(i)]) * frac;
}

QByteArray PcmConverter::convert(const QByteArray& input)
{
    if (isPassthrough())
        return input;

    const int bps        = bytesPerSample();
    const int frameBytes = bps * m_inChannels;
    QByteArray data = m_partial;
    data.append(input);
    const int frames = int(data.size() / frameBytes);
    m_partial = data.mid(frames * frameBytes);

    // Decode and average the channels to mono.
    std::vector<float> mono(static_cast<size_t>(frames));
    const char* p = data.constData();
    for (int f = 0; f < frames; ++f) {
        float sum = 0.0f;
        for (int ch = 0; ch < m_inChannels; ++ch, p += bps)
            sum += sampleAt(p);
        mono[size_t(f)] = sum / float(m_inChannels);
    }

    QByteArray out;
    if (m_inRate == kOutRate) {
        out.resize(frames * 2);
        for (int f = 0; f < frames; ++f)
            putInt16(out, f, toInt16(mono[size_t(f)]));
        return out;
    }

    m_hist.insert(m_hist.end(), mono.begin(), mono.end());

    // Each output sample is the filter centred on its position in the input.
    // Weights are normalized per sample so the passband gain is exactly 1.
    // Window edges are integer arithmetic, like the position, so which input
    // samples an output uses never depends on how the input was chunked.
    std::vector<qint16> res;
    res.reserve(size_t(frames) * kOutRate / size_t(m_inRate) + 2);
    const qint64 histNum = qint64(m_hist.size()) * kOutRate;
    while (m_posNum + m_halfWidthNum < histNum) {   // else needs input not yet here
        const int lo = int(qMax<qint64>(0, ceilDiv(m_posNum - m_halfWidthNum, kOutRate)));
        const int hi = int(floorDiv(m_posNum + m_halfWidthNum, kOutRate));
        double acc = 0.0, wsum = 0.0;
        for (int i = lo; i <= hi; ++i) {
            const double w = kernel(double(qint64(i) * kOutRate - m_posNum) / kOutRate);
            acc  += w * m_hist[size_t(i)];
            wsum += w;
        }
        res.push_back(toInt16(wsum != 0.0 ? acc / wsum : 0.0));
        m_posNum += m_inRate;
    }

    // Drop input no future output can reach.
    const int keepFrom = int(floorDiv(m_posNum - m_halfWidthNum, kOutRate)) - 1;
    if (keepFrom > 0) {
        m_hist.erase(m_hist.begin(), m_hist.begin() + keepFrom);
        m_posNum -= qint64(keepFrom) * kOutRate;
    }

    out.resize(int(res.size()) * 2);
    for (int i = 0; i < int(res.size()); ++i)
        putInt16(out, i, res[size_t(i)]);
    return out;
}
