#include <QtTest>
#include <QtEndian>
#include <cmath>
#include <complex>
#include <cstring>
#include <vector>
#include "pcmconverter.h"

// Unit tests for PcmConverter: device PCM (any rate / channel count / sample
// format) → the STT format, mono / 16 kHz / signed 16-bit.
namespace {

constexpr double kPi = 3.14159265358979323846;
using Fmt = PcmConverter::SampleFormat;

void putSample(QByteArray& out, Fmt fmt, double v)
{
    char b[4];
    switch (fmt) {
    case Fmt::UInt8:
        out.append(char(quint8(qBound(0.0, std::round(v * 128.0 + 128.0), 255.0))));
        return;
    case Fmt::Int16:
        qToLittleEndian<qint16>(qint16(qBound(-32768.0, std::round(v * 32768.0), 32767.0)), b);
        out.append(b, 2);
        return;
    case Fmt::Int32:
        qToLittleEndian<qint32>(qint32(qBound(-2147483648.0, std::round(v * 2147483648.0),
                                              2147483647.0)), b);
        out.append(b, 4);
        return;
    case Fmt::Float: {
        const float f = float(v);
        quint32 bits;
        std::memcpy(&bits, &f, sizeof bits);
        qToLittleEndian<quint32>(bits, b);
        out.append(b, 4);
        return;
    }
    }
}

// `seconds` of a sine at `freqHz` (same on every channel).
QByteArray sine(int rate, int channels, Fmt fmt, double freqHz, double amp, double seconds)
{
    QByteArray out;
    const int n = int(rate * seconds);
    for (int i = 0; i < n; ++i) {
        const double v = amp * std::sin(2.0 * kPi * freqHz * i / rate);
        for (int c = 0; c < channels; ++c)
            putSample(out, fmt, v);
    }
    return out;
}

std::vector<double> decode16(const QByteArray& pcm)
{
    std::vector<double> s(size_t(pcm.size() / 2));
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = qFromLittleEndian<qint16>(pcm.constData() + 2 * i) / 32768.0;
    return s;
}

// Amplitude of the `freqHz` component, ignoring the first `skip` samples.
double toneAmplitude(const std::vector<double>& s, double freqHz, size_t skip = 200)
{
    std::complex<double> acc = 0.0;
    size_t n = 0;
    for (size_t i = skip; i < s.size(); ++i, ++n)
        acc += s[i] * std::polar(1.0, -2.0 * kPi * freqHz * double(i) / PcmConverter::kOutRate);
    return n ? 2.0 * std::abs(acc) / double(n) : 0.0;
}

double rms(const std::vector<double>& s, size_t skip = 200)
{
    double sum = 0.0;
    size_t n = 0;
    for (size_t i = skip; i < s.size(); ++i, ++n)
        sum += s[i] * s[i];
    return n ? std::sqrt(sum / double(n)) : 0.0;
}

QByteArray convertAll(int rate, int channels, Fmt fmt, const QByteArray& in)
{
    PcmConverter c;
    c.configure(rate, channels, fmt);
    return c.convert(in);
}

} // namespace

class PcmConverterTest : public QObject
{
    Q_OBJECT

private slots:
    void passthroughReturnsInput();
    void downmixesToMono();
    void convertsSampleFormats();
    void downsampleKeepsSpeechBand();
    void downsampleRemovesContentAboveNyquist();
    void resamplesFractionalRatio();
    void upsamplesLowRateMic();
    void chunkedMatchesWhole_data();
    void chunkedMatchesWhole();
    void resetStartsFresh();
};

void PcmConverterTest::passthroughReturnsInput()
{
    PcmConverter c;
    c.configure(16000, 1, Fmt::Int16);
    QVERIFY(c.isPassthrough());
    const QByteArray in = sine(16000, 1, Fmt::Int16, 440, 0.3, 0.1);
    QCOMPARE(c.convert(in), in);
}

void PcmConverterTest::downmixesToMono()
{
    QByteArray in;
    for (double v : { 1000.0, 3000.0, -2000.0, 0.0 })   // two stereo frames
        putSample(in, Fmt::Int16, v / 32768.0);
    const std::vector<double> out = decode16(convertAll(16000, 2, Fmt::Int16, in));
    QCOMPARE(out.size(), size_t(2));
    QCOMPARE(qRound(out[0] * 32768.0), 2000);
    QCOMPARE(qRound(out[1] * 32768.0), -1000);
}

void PcmConverterTest::convertsSampleFormats()
{
    auto first16 = [](Fmt fmt, double v) {
        QByteArray in;
        putSample(in, fmt, v);
        return int(qFromLittleEndian<qint16>(convertAll(16000, 1, fmt, in).constData()));
    };
    QCOMPARE(first16(Fmt::Float, 0.5), 16384);
    QCOMPARE(first16(Fmt::Float, -1.0), -32768);
    QCOMPARE(first16(Fmt::Float, 1.5), 32767);     // clipped, not wrapped
    QCOMPARE(first16(Fmt::Int32, 0.5), 16384);
    QCOMPARE(first16(Fmt::UInt8, 0.0), 0);
    QCOMPARE(first16(Fmt::UInt8, -1.0), -32768);

    QByteArray nan;
    putSample(nan, Fmt::Float, std::nan(""));
    QCOMPARE(int(qFromLittleEndian<qint16>(convertAll(16000, 1, Fmt::Float, nan).constData())), 0);
}

void PcmConverterTest::downsampleKeepsSpeechBand()
{
    // The common fallback: a 48 kHz stereo float device.
    const double secs = 1.0;
    for (double f : { 300.0, 1000.0, 3000.0, 5000.0 }) {
        const std::vector<double> out =
            decode16(convertAll(48000, 2, Fmt::Float, sine(48000, 2, Fmt::Float, f, 0.5, secs)));
        QVERIFY2(std::abs(double(out.size()) - 16000 * secs) <= 40,
                 qPrintable(QStringLiteral("%1 output samples for %2 s").arg(out.size()).arg(secs)));
        const double a = toneAmplitude(out, f);
        QVERIFY2(std::abs(a - 0.5) < 0.005,
                 qPrintable(QStringLiteral("%1 Hz came out at amplitude %2").arg(f).arg(a)));
    }
}

void PcmConverterTest::downsampleRemovesContentAboveNyquist()
{
    // 12 kHz cannot exist at 16 kHz.  Plain decimation would fold it to a
    // full-strength 4 kHz tone in the middle of the speech band.
    const std::vector<double> out =
        decode16(convertAll(48000, 1, Fmt::Float, sine(48000, 1, Fmt::Float, 12000, 0.5, 1.0)));
    QVERIFY2(toneAmplitude(out, 4000) < 0.001,
             qPrintable(QStringLiteral("alias at 4 kHz: %1").arg(toneAmplitude(out, 4000))));
    QVERIFY2(rms(out) < 0.002, qPrintable(QStringLiteral("residual RMS %1").arg(rms(out))));
}

void PcmConverterTest::resamplesFractionalRatio()
{
    const std::vector<double> out =
        decode16(convertAll(44100, 1, Fmt::Int16, sine(44100, 1, Fmt::Int16, 1000, 0.5, 1.0)));
    QVERIFY(std::abs(double(out.size()) - 16000) <= 40);
    QVERIFY2(std::abs(toneAmplitude(out, 1000) - 0.5) < 0.005,
             qPrintable(QStringLiteral("amplitude %1").arg(toneAmplitude(out, 1000))));
}

void PcmConverterTest::upsamplesLowRateMic()
{
    const std::vector<double> out =
        decode16(convertAll(8000, 1, Fmt::Int16, sine(8000, 1, Fmt::Int16, 1000, 0.5, 1.0)));
    QVERIFY(std::abs(double(out.size()) - 16000) <= 40);
    QVERIFY2(std::abs(toneAmplitude(out, 1000) - 0.5) < 0.005,
             qPrintable(QStringLiteral("amplitude %1").arg(toneAmplitude(out, 1000))));
}

void PcmConverterTest::chunkedMatchesWhole_data()
{
    QTest::addColumn<int>("rate");
    QTest::addColumn<int>("channels");
    QTest::addColumn<int>("format");
    QTest::newRow("48k stereo float") << 48000 << 2 << int(Fmt::Float);
    QTest::newRow("44.1k mono int16") << 44100 << 1 << int(Fmt::Int16);
    QTest::newRow("16k stereo int32") << 16000 << 2 << int(Fmt::Int32);
    QTest::newRow("8k mono uint8")    <<  8000 << 1 << int(Fmt::UInt8);
}

void PcmConverterTest::chunkedMatchesWhole()
{
    QFETCH(int, rate);
    QFETCH(int, channels);
    QFETCH(int, format);
    const Fmt fmt = Fmt(format);

    // A mix of tones so every output sample depends on its neighbours.
    QByteArray in = sine(rate, channels, fmt, 440, 0.3, 0.5);
    const QByteArray other = sine(rate, channels, fmt, 2900, 0.2, 0.5);
    in.append(other);

    const QByteArray whole = convertAll(rate, channels, fmt, in);

    // Chunk sizes that split frames and samples mid-way, like a device might.
    PcmConverter c;
    c.configure(rate, channels, fmt);
    QByteArray pieces;
    const int sizes[] = { 1, 7, 333, 4096, 2, 961 };
    int k = 0;
    for (int off = 0; off < in.size(); ++k) {
        const int n = sizes[k % 6];
        pieces.append(c.convert(in.mid(off, n)));
        off += n;
    }
    QCOMPARE(pieces.size(), whole.size());
    QVERIFY(pieces == whole);
}

void PcmConverterTest::resetStartsFresh()
{
    const QByteArray in = sine(48000, 2, Fmt::Float, 700, 0.4, 0.2);
    PcmConverter c;
    c.configure(48000, 2, Fmt::Float);
    const QByteArray first = c.convert(in);
    c.convert(in.left(1234));   // leave a partial frame and filter history behind
    c.reset();
    QCOMPARE(c.convert(in), first);
}

QTEST_APPLESS_MAIN(PcmConverterTest)
#include "tst_pcmconverter.moc"
