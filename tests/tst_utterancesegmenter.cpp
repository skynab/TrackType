#include <QtTest>
#include <QtEndian>
#include <cmath>

#include "pcmformat.h"
#include "utterancesegmenter.h"

// UtteranceSegmenter with synthetic audio: a 440 Hz tone is speech, digital
// zeros are silence.  Covers when utterances start and end, the lead-in,
// partial pacing, the length cap and session boundaries, without whisper.

namespace {

constexpr double kPi = 3.14159265358979323846;   // M_PI is not standard (MSVC)

// `ms` of a 440 Hz tone (RMS ≈ 0.28, well above any speech threshold).
QByteArray speech(int ms)
{
    const int n = int(PcmFormat::bytesForMs(ms) / PcmFormat::kBytesPerSample);
    QByteArray pcm(n * PcmFormat::kBytesPerSample, Qt::Uninitialized);
    for (int i = 0; i < n; ++i) {
        const double v = 0.4 * std::sin(2.0 * kPi * 440.0 * i / PcmFormat::kSampleRate);
        qToLittleEndian<qint16>(qint16(v * 32767), pcm.data() + i * PcmFormat::kBytesPerSample);
    }
    return pcm;
}

QByteArray silence(int ms)
{
    return QByteArray(int(PcmFormat::bytesForMs(ms)), '\0');
}

struct Event
{
    char kind;      // 'P' partial, 'F' final
    int  ms;        // length of the audio handed over
    int  voicedMs;  // finals only
    bool operator==(const Event& o) const
    {
        return kind == o.kind && ms == o.ms && voicedMs == o.voicedMs;
    }
};

// A segmenter whose handlers record what they were given.
struct Recorder
{
    QList<Event> events;
    bool allowPartials = true;
    int  partialCostMs = 0;

    UtteranceSegmenter segmenter{{
        [this]{ return allowPartials; },
        [this](const QByteArray& pcm){
            events.append({'P', int(PcmFormat::msForBytes(pcm.size())), 0});
            return partialCostMs;
        },
        [this](const QByteArray& pcm, int voicedMs){
            events.append({'F', int(PcmFormat::msForBytes(pcm.size())), voicedMs});
        },
    }};

    QList<Event> of(char kind) const
    {
        QList<Event> out;
        for (const Event& e : events)
            if (e.kind == kind)
                out.append(e);
        return out;
    }
};

} // namespace

QT_BEGIN_NAMESPACE
namespace QTest {
template <> char* toString(const Event& e)
{
    return qstrdup(QByteArray(1, e.kind) + ' ' + QByteArray::number(e.ms) + "ms voiced "
                   + QByteArray::number(e.voicedMs));
}
} // namespace QTest
QT_END_NAMESPACE

class UtteranceSegmenterTest : public QObject
{
    Q_OBJECT

private slots:
    void silenceProducesNothing();
    void utteranceEndsAfterSilence();
    void blipIsDropped();
    void partialsEvery800msWhenCheap();
    void slowPartialsAreSpacedOut();
    void disallowedPartialStaysDue();
    void longSpeechIsCutAtMaxLength();
    void endSessionFinalizesOpenUtterance();
    void endSessionWithoutSpeechDoesNothing();
    void discardUtteranceDropsWithoutFinal();
    void bufferSizeDoesNotMatter();
};

void UtteranceSegmenterTest::silenceProducesNothing()
{
    Recorder r;
    r.segmenter.push(silence(5000));
    QVERIFY(r.events.isEmpty());
    QVERIFY(!r.segmenter.inSpeech());
}

void UtteranceSegmenterTest::utteranceEndsAfterSilence()
{
    Recorder r;
    r.allowPartials = false;
    r.segmenter.push(silence(500));
    r.segmenter.push(speech(1000));
    QVERIFY(r.segmenter.inSpeech());
    r.segmenter.push(silence(UtteranceSegmenter::kFinalizeSilenceMs - 20));
    QVERIFY(r.of('F').isEmpty());   // one frame short of the gap

    r.segmenter.push(silence(20));
    // 300 ms lead-in + 1 s of speech + the 1 s of trailing silence.
    QCOMPARE(r.of('F'), (QList<Event>{{'F', 2300, 1000}}));
    QVERIFY(!r.segmenter.inSpeech());
}

void UtteranceSegmenterTest::blipIsDropped()
{
    Recorder r;
    r.segmenter.push(silence(500));
    r.segmenter.push(speech(60));   // a click: under kMinVoicedMs
    r.segmenter.push(silence(1500));
    QVERIFY(r.events.isEmpty());
}

void UtteranceSegmenterTest::partialsEvery800msWhenCheap()
{
    Recorder r;
    r.segmenter.push(silence(300));
    r.segmenter.push(speech(2000));
    // Each partial is the whole utterance so far, lead-in included.
    QCOMPARE(r.of('P'), (QList<Event>{{'P', 300 + 800, 0}, {'P', 300 + 1600, 0}}));
    QCOMPARE(r.segmenter.partialIntervalMs(), UtteranceSegmenter::kPartialIntervalMs);
}

void UtteranceSegmenterTest::slowPartialsAreSpacedOut()
{
    Recorder r;
    r.partialCostMs = 1000;   // → at least 2 s between partials
    r.segmenter.push(speech(3000));
    QCOMPARE(r.of('P'), (QList<Event>{{'P', 800, 0}, {'P', 2800, 0}}));
    QCOMPARE(r.segmenter.partialIntervalMs(), 2000);

    r.partialCostMs = 9000;   // twice that is over the cap
    r.segmenter.push(speech(2000));
    QCOMPARE(r.segmenter.partialIntervalMs(), UtteranceSegmenter::kMaxPartialIntervalMs);
}

void UtteranceSegmenterTest::disallowedPartialStaysDue()
{
    Recorder r;
    r.allowPartials = false;   // e.g. the recognizer is behind
    r.segmenter.push(speech(1500));
    QVERIFY(r.of('P').isEmpty());

    r.allowPartials = true;    // caught up: runs on the very next frame
    r.segmenter.push(speech(20));
    QCOMPARE(r.of('P'), (QList<Event>{{'P', 1520, 0}}));
}

void UtteranceSegmenterTest::longSpeechIsCutAtMaxLength()
{
    Recorder r;
    r.allowPartials = false;
    r.segmenter.push(speech(UtteranceSegmenter::kMaxUtteranceMs + 1000));
    QCOMPARE(r.of('F'), (QList<Event>{{'F', UtteranceSegmenter::kMaxUtteranceMs,
                                       UtteranceSegmenter::kMaxUtteranceMs}}));
    QVERIFY(r.segmenter.inSpeech());   // the rest is the next utterance
    QCOMPARE(r.segmenter.utteranceMs(), 1000);
}

void UtteranceSegmenterTest::endSessionFinalizesOpenUtterance()
{
    Recorder r;
    r.allowPartials = false;
    r.segmenter.push(silence(300));
    r.segmenter.push(speech(500));
    r.segmenter.endSession();   // stopped right after the last word
    QCOMPARE(r.of('F'), (QList<Event>{{'F', 800, 500}}));

    // The next session starts without the old lead-in.
    r.segmenter.push(speech(500));
    r.segmenter.push(silence(1000));
    QCOMPARE(r.of('F').last(), (Event{'F', 1500, 500}));
}

void UtteranceSegmenterTest::endSessionWithoutSpeechDoesNothing()
{
    Recorder r;
    r.segmenter.push(silence(2000));
    r.segmenter.endSession();
    QVERIFY(r.events.isEmpty());
}

void UtteranceSegmenterTest::discardUtteranceDropsWithoutFinal()
{
    Recorder r;
    r.segmenter.push(speech(500));
    r.segmenter.discardUtterance();   // e.g. a new model was loaded
    r.segmenter.push(silence(1500));
    QVERIFY(r.of('F').isEmpty());
}

void UtteranceSegmenterTest::bufferSizeDoesNotMatter()
{
    // Decisions are per 20 ms frame, whatever buffers the audio backend
    // delivers, odd sizes that split a sample included.
    const QByteArray audio = silence(400) + speech(900) + silence(1100)
                           + speech(1500) + silence(1000);

    Recorder whole;
    whole.segmenter.push(audio);

    Recorder chunked;
    for (qsizetype i = 0; i < audio.size(); i += 37)
        chunked.segmenter.push(audio.mid(i, 37));

    QCOMPARE(whole.of('F').size(), 2);
    QCOMPARE(chunked.events, whole.events);
}

QTEST_GUILESS_MAIN(UtteranceSegmenterTest)
#include "tst_utterancesegmenter.moc"
