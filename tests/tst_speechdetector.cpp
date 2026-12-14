#include <QtTest>
#include <QtEndian>
#include <cmath>
#include <random>
#include "speechdetector.h"

// Unit tests for SpeechDetector: fixed 20 ms frames, speech decided against an
// adaptive noise floor.
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kRate = PcmFormat::kSampleRate;

// Mono 16 kHz s16: optional tone (RMS `toneRms`) plus white noise (RMS `noiseRms`).
QByteArray signal(double seconds, double toneRms, double noiseRms, unsigned seed = 1)
{
    std::mt19937 rng(seed);
    std::normal_distribution<double> noise(0.0, noiseRms > 0 ? noiseRms : 1.0);
    const int n = int(kRate * seconds);
    QByteArray out(n * 2, Qt::Uninitialized);
    const double amp = toneRms * std::sqrt(2.0);
    for (int i = 0; i < n; ++i) {
        double v = amp * std::sin(2.0 * kPi * 440.0 * i / kRate);
        if (noiseRms > 0)
            v += noise(rng);
        const double s = qBound(-32768.0, std::round(v * 32768.0), 32767.0);
        qToLittleEndian<qint16>(qint16(s), out.data() + 2 * i);
    }
    return out;
}

int countSpeech(const QList<SpeechDetector::Frame>& frames, int from = 0)
{
    int n = 0;
    for (int i = from; i < frames.size(); ++i)
        n += frames[i].speech ? 1 : 0;
    return n;
}

} // namespace

class SpeechDetectorTest : public QObject
{
    Q_OBJECT

private slots:
    void holdsPartialFrames();
    void framesDoNotDependOnBufferSize();
    void speechAtSessionStartIsDetected();
    void talkingFromTheStartDoesNotLockSpeechOut();
    void steadyNoiseAboveOldThresholdIsNotSpeech();
    void speechOverSteadyNoiseIsDetected();
    void quietVoiceInQuietRoomIsDetected();
    void digitalSilenceDoesNotLowerTheFloor();
    void floorDoesNotRiseDuringContinuousSpeech();
};

void SpeechDetectorTest::holdsPartialFrames()
{
    SpeechDetector d;
    const QByteArray s = signal(0.05, 0.1, 0.0);
    QCOMPARE(d.push(s.left(100)).size(), 0);
    const QList<SpeechDetector::Frame> f = d.push(s.mid(100, SpeechDetector::kFrameBytes - 100));
    QCOMPARE(f.size(), 1);
    QCOMPARE(f.first().pcm, s.left(SpeechDetector::kFrameBytes));
}

void SpeechDetectorTest::framesDoNotDependOnBufferSize()
{
    QByteArray s = signal(1.0, 0.0, 0.004, 3);
    s.append(signal(1.0, 0.08, 0.004, 4));
    s.append(signal(1.0, 0.0, 0.004, 5));

    SpeechDetector whole;
    const QList<SpeechDetector::Frame> a = whole.push(s);

    SpeechDetector pieces;
    QList<SpeechDetector::Frame> b;
    const int sizes[] = { 320, 7, 1000, 160, 4096, 33 };   // 10 ms, odd, 31 ms, ...
    for (int off = 0, k = 0; off < s.size(); ++k) {
        const int n = sizes[k % 6];
        b.append(pieces.push(s.mid(off, n)));
        off += n;
    }
    QCOMPARE(b.size(), a.size());
    for (int i = 0; i < a.size(); ++i) {
        QCOMPARE(b[i].pcm, a[i].pcm);
        QCOMPARE(b[i].speech, a[i].speech);
    }
}

void SpeechDetectorTest::speechAtSessionStartIsDetected()
{
    // No history yet: the first words of a session must still count.
    SpeechDetector d;
    const QList<SpeechDetector::Frame> f = d.push(signal(1.0, 0.05, 0.002));
    QCOMPARE(countSpeech(f), f.size());
}

void SpeechDetectorTest::talkingFromTheStartDoesNotLockSpeechOut()
{
    // Worst case: loud, unbroken voice from the first frame, so the history
    // holds nothing but speech.  The cap keeps it detected.
    SpeechDetector d;
    const QList<SpeechDetector::Frame> f = d.push(signal(5.0, 0.1, 0.0));
    QCOMPARE(countSpeech(f), f.size());
    QCOMPARE(d.threshold(), SpeechDetector::kMaxThreshold);
}

void SpeechDetectorTest::steadyNoiseAboveOldThresholdIsNotSpeech()
{
    // A fan at RMS 0.022 is above the old fixed 0.015 threshold, so pauses
    // were never seen and utterances only ended at the 20 s cap.
    SpeechDetector d;
    const QList<SpeechDetector::Frame> f = d.push(signal(5.0, 0.0, 0.022, 9));
    const int adapted = SpeechDetector::kHistoryFrames;   // once 3 s of history exist
    QCOMPARE(countSpeech(f, adapted), 0);
    QVERIFY(d.threshold() > 0.03f);
}

void SpeechDetectorTest::speechOverSteadyNoiseIsDetected()
{
    SpeechDetector d;
    d.push(signal(3.0, 0.0, 0.022, 9));
    const QList<SpeechDetector::Frame> f = d.push(signal(1.0, 0.12, 0.022, 10));
    QCOMPARE(countSpeech(f), f.size());
}

void SpeechDetectorTest::quietVoiceInQuietRoomIsDetected()
{
    // A distant voice at RMS 0.012 stayed under the old fixed 0.015.
    SpeechDetector d;
    d.push(signal(3.0, 0.0, 0.0015, 2));
    QVERIFY(d.threshold() < 0.012f);
    const QList<SpeechDetector::Frame> f = d.push(signal(1.0, 0.012, 0.0015, 3));
    QCOMPARE(countSpeech(f), f.size());
}

void SpeechDetectorTest::digitalSilenceDoesNotLowerTheFloor()
{
    SpeechDetector d;
    d.push(signal(3.0, 0.0, 0.022, 9));
    const float before = d.threshold();
    d.push(QByteArray(PcmFormat::bytesForMs(2000), '\0'));   // 2 s of exact zeros (muted mic)
    QCOMPARE(d.threshold(), before);
    QCOMPARE(countSpeech(d.push(signal(1.0, 0.0, 0.022, 11))), 0);
}

void SpeechDetectorTest::floorDoesNotRiseDuringContinuousSpeech()
{
    // 6 s of talking: 200 ms of voice, then a 60 ms gap between words.  The
    // gaps keep the floor at the background, so speech stays speech.
    SpeechDetector d;
    d.push(signal(1.0, 0.0, 0.003, 1));
    QByteArray talk;
    for (int i = 0; i < 23; ++i) {
        talk.append(signal(0.2, 0.1, 0.003, 20 + i));
        talk.append(signal(0.06, 0.0, 0.003, 50 + i));
    }
    const QList<SpeechDetector::Frame> f = d.push(talk);
    int voiceFrames = 0, voiceDetected = 0;
    for (int i = 0; i < f.size(); ++i) {
        const bool isVoice = (i % 13) < 10;   // 10 voice frames, 3 gap frames
        if (isVoice) {
            ++voiceFrames;
            voiceDetected += f[i].speech ? 1 : 0;
        }
    }
    QCOMPARE(voiceDetected, voiceFrames);
    QVERIFY(d.threshold() < 0.02f);
}

QTEST_APPLESS_MAIN(SpeechDetectorTest)
#include "tst_speechdetector.moc"
