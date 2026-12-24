#include <QtTest>

#include "pcmformat.h"
#include "recognitionsession.h"
#include "speechdecoder.h"
#include "synthaudio.h"

// RecognitionSession over a fake decoder with synthetic audio (a 440 Hz tone
// is speech, zeros are silence): what each decode is asked for (preview or
// final, beam, language, prompt), when partials are skipped, and how failures
// are reported.  No whisper.

namespace {

using SynthAudio::speech;
using SynthAudio::silence;

// Records every request; finals answer "final 1", "final 2", ...
class FakeDecoder : public SpeechDecoder
{
public:
    bool      multilingual = false;
    Detection detection{QStringLiteral("de"), 0.9f};
    bool      fail = false;
    bool      noise = false;   // finals have no text, as for a cough
    int       detections = 0;
    QList<Request> requests;

    bool isMultilingual() const override { return multilingual; }
    Detection detectLanguage(const std::vector<float>&) override
    {
        ++detections;
        return detection;
    }
    std::optional<QString> transcribe(const std::vector<float>& samples,
                                      const Request& request) override
    {
        requests << request;
        if (fail || samples.empty())
            return std::nullopt;
        if (request.preview)
            return QStringLiteral("partial");
        if (noise)
            return QString();
        return QStringLiteral("final %1").arg(++m_finals);
    }

    QList<Request> finals() const
    {
        QList<Request> out;
        for (const Request& r : requests)
            if (!r.preview)
                out << r;
        return out;
    }
    QList<Request> previews() const
    {
        QList<Request> out;
        for (const Request& r : requests)
            if (r.preview)
                out << r;
        return out;
    }

private:
    int m_finals = 0;
};

// A session over a FakeDecoder whose handlers record what came out.
struct Harness
{
    FakeDecoder decoder;
    QStringList partials;
    QStringList finals;
    int         failures = 0;
    qsizetype   finalsAtFailure = 0;   // how many had come at the last failure
    int         lag = 0;   // what lagMs() answers

    RecognitionSession session{{
        [this]{ return lag; },
        [this](const QString& t){ partials << t; },
        [this](const QString& t){ finals << t; },
        [this]{ ++failures; finalsAtFailure = finals.size(); },
    }};

    Harness() { session.setDecoder(&decoder); }

    // One utterance: `ms` of speech, then enough silence to finalize it.
    void say(int ms = 2000)
    {
        session.push(speech(ms));
        session.push(silence(UtteranceSegmenter::kFinalizeSilenceMs + 200));
    }
};

} // namespace

class RecognitionSessionTest : public QObject
{
    Q_OBJECT

private slots:
    void finalsUseBeamPartialsArePreviews();
    void englishOnlyModelDecodesEnglish();
    void fixedLanguageIsUsedAsIs();
    void autoDetectsOnceThenLocksForTheSession();
    void contextPromptsTheNextDecode();
    void contextIsCutAtAWordBoundary();
    void vocabularyPromptsEveryDecode();
    void vocabularyKeepsWholeTermsWithinTheLimit();
    void partialsSkippedWhileBehindOrEnding();
    void utteranceWithoutTextStillEnds();
    void failureReportedOncePerSession();
    void failureFollowsItsFinal();
    void withoutDecoderAudioIsIgnored();
    void newDecoderDropsTheOpenUtterance();
    void endSessionFinalizesTheOpenUtterance();
    void beamSizeIsBounded();
};

void RecognitionSessionTest::finalsUseBeamPartialsArePreviews()
{
    Harness h;
    h.say();
    QCOMPARE(h.finals, QStringList{"final 1"});
    QVERIFY(!h.partials.isEmpty());

    const auto finals = h.decoder.finals();
    QCOMPARE(finals.size(), 1);
    QCOMPARE(finals[0].beamSize, DecodeOptions{}.beamSize);
    for (const SpeechDecoder::Request& r : h.decoder.previews())
        QCOMPARE(r.beamSize, 1);   // greedy: quick enough to keep up
}

void RecognitionSessionTest::englishOnlyModelDecodesEnglish()
{
    Harness h;
    h.session.setLanguage("fr");   // the model cannot
    h.say();
    for (const SpeechDecoder::Request& r : h.decoder.requests)
        QCOMPARE(r.language, QStringLiteral("en"));
    QCOMPARE(h.decoder.detections, 0);
}

void RecognitionSessionTest::fixedLanguageIsUsedAsIs()
{
    Harness h;
    h.decoder.multilingual = true;
    h.session.setLanguage("fr");
    h.say();
    for (const SpeechDecoder::Request& r : h.decoder.requests)
        QCOMPARE(r.language, QStringLiteral("fr"));
    QCOMPARE(h.decoder.detections, 0);
}

void RecognitionSessionTest::autoDetectsOnceThenLocksForTheSession()
{
    Harness h;
    h.decoder.multilingual = true;
    h.session.setLanguage("auto");

    h.say();   // nothing known yet: previews let the decoder detect
    QCOMPARE(h.decoder.previews().first().language, QStringLiteral("auto"));
    QCOMPARE(h.decoder.detections, 1);
    QCOMPARE(h.decoder.finals().last().language, QStringLiteral("de"));

    h.say();   // locked: no detection, previews and finals in German
    QCOMPARE(h.decoder.detections, 1);
    QCOMPARE(h.decoder.requests.last().language, QStringLiteral("de"));

    h.session.endSession();   // the lock ends with the session
    h.say();
    QCOMPARE(h.decoder.detections, 2);
}

void RecognitionSessionTest::contextPromptsTheNextDecode()
{
    Harness h;
    h.say();
    h.say();
    for (const SpeechDecoder::Request& r : h.decoder.requests)
        QVERIFY(r.prompt.isEmpty());   // off by default

    Harness c;
    DecodeOptions o;
    o.useContext = true;
    c.session.setOptions(o);
    c.say();
    QVERIFY(c.decoder.finals().last().prompt.isEmpty());
    c.say();
    QCOMPARE(c.decoder.finals().last().prompt, QStringLiteral("final 1"));
    c.say();
    QCOMPARE(c.decoder.finals().last().prompt, QStringLiteral("final 1 final 2"));

    c.session.endSession();   // the next session may be in another document
    c.say();
    QVERIFY(c.decoder.finals().last().prompt.isEmpty());
}

void RecognitionSessionTest::vocabularyPromptsEveryDecode()
{
    Harness h;
    h.session.setVocabulary({"OptiTrack", "Motive"});
    h.say();
    h.session.endSession();   // it is the user's, not the session's
    h.say();
    QVERIFY(!h.decoder.previews().isEmpty());
    for (const SpeechDecoder::Request& r : h.decoder.requests)
        QCOMPARE(r.prompt, QStringLiteral("OptiTrack, Motive."));

    DecodeOptions o;
    o.useContext = true;
    h.session.setOptions(o);
    h.say();
    h.say();
    QCOMPARE(h.decoder.finals().last().prompt, QStringLiteral("OptiTrack, Motive. final 3"));

    h.session.setVocabulary({});
    h.session.endSession();
    h.say();
    QVERIFY(h.decoder.finals().last().prompt.isEmpty());
}

void RecognitionSessionTest::vocabularyKeepsWholeTermsWithinTheLimit()
{
    QStringList terms;
    for (int i = 100; i < 300; ++i)
        terms << QStringLiteral("term%1").arg(i);
    Harness h;
    h.session.setVocabulary(terms);
    h.say();
    const QString prompt = h.decoder.finals().last().prompt;
    QVERIFY(prompt.size() <= RecognitionSession::kMaxVocabularyChars);
    QVERIFY(prompt.size() > RecognitionSession::kMaxVocabularyChars - 10);
    QVERIFY(prompt.startsWith(QLatin1String("term100, term101, ")));
    const QStringList kept = prompt.chopped(1).split(QStringLiteral(", "));
    QCOMPARE(kept, terms.mid(0, kept.size()));
}

void RecognitionSessionTest::contextIsCutAtAWordBoundary()
{
    Harness h;
    DecodeOptions o;
    o.useContext = true;
    h.session.setOptions(o);
    // Enough utterances to pass the limit several times over.
    for (int i = 0; i < 60; ++i)
        h.say(600);
    // The last decode was prompted with the text before it: its tail, cut
    // just after a space (a whole word), within the limit.
    const QString prompt = h.decoder.finals().last().prompt;
    const QString before = h.finals.mid(0, h.finals.size() - 1).join(QLatin1Char(' '));
    QVERIFY(before.size() > RecognitionSession::kMaxContextChars);
    QVERIFY(prompt.size() <= RecognitionSession::kMaxContextChars);
    QVERIFY2(before.endsWith(QLatin1Char(' ') + prompt), qPrintable(prompt));
}

void RecognitionSessionTest::partialsSkippedWhileBehindOrEnding()
{
    Harness h;
    h.lag = RecognitionSession::kMaxPartialLagMs + 1;   // behind
    h.say();
    QCOMPARE(h.decoder.previews().size(), 0);
    QCOMPARE(h.finals.size(), 1);   // the final is never skipped

    h.lag = -1;   // ending
    h.say();
    QCOMPARE(h.decoder.previews().size(), 0);

    h.lag = RecognitionSession::kMaxPartialLagMs;   // just keeping up
    h.say();
    QVERIFY(h.decoder.previews().size() > 0);
}

// The partials of a noise may be on screen: an empty final ends them.
void RecognitionSessionTest::utteranceWithoutTextStillEnds()
{
    Harness h;
    h.session.setOptions({5, true});
    h.decoder.noise = true;
    h.say();
    QVERIFY(!h.partials.isEmpty());
    QCOMPARE(h.finals, QStringList{QString()});
    QCOMPARE(h.failures, 0);

    h.decoder.noise = false;
    h.say();
    QCOMPARE(h.finals, (QStringList{QString(), QStringLiteral("final 1")}));
    QCOMPARE(h.decoder.finals().last().prompt, QString());   // nothing to continue
}

void RecognitionSessionTest::failureFollowsItsFinal()
{
    Harness h;
    h.lag = -1;   // no partials: the final is what fails
    h.decoder.fail = true;
    h.say();
    QCOMPARE(h.failures, 1);
    QCOMPARE(h.finalsAtFailure, 1);
}

void RecognitionSessionTest::failureReportedOncePerSession()
{
    Harness h;
    h.decoder.fail = true;
    h.say();
    h.say();
    QCOMPARE(h.failures, 1);
    QCOMPARE(h.finals, (QStringList{QString(), QString()}));   // both still end
    QVERIFY(h.partials.isEmpty());

    h.session.endSession();
    h.say();
    QCOMPARE(h.failures, 2);
}

void RecognitionSessionTest::withoutDecoderAudioIsIgnored()
{
    Harness h;
    h.session.setDecoder(nullptr);
    QVERIFY(!h.session.hasDecoder());
    h.say();
    h.session.endSession();
    QVERIFY(h.decoder.requests.isEmpty());
}

void RecognitionSessionTest::newDecoderDropsTheOpenUtterance()
{
    Harness h;
    h.lag = -1;   // no partials: only the final would decode
    h.session.push(speech(1500));   // open, not finalized
    FakeDecoder other;
    h.session.setDecoder(&other);
    h.session.endSession();
    QVERIFY(h.decoder.requests.isEmpty());
    QVERIFY(other.requests.isEmpty());
    QVERIFY(h.finals.isEmpty());
}

void RecognitionSessionTest::endSessionFinalizesTheOpenUtterance()
{
    Harness h;
    h.session.push(speech(1500));   // the user stops mid-sentence
    QVERIFY(h.finals.isEmpty());
    h.session.endSession();
    QCOMPARE(h.finals, QStringList{"final 1"});
}

void RecognitionSessionTest::beamSizeIsBounded()
{
    RecognitionSession session({});
    session.setOptions({20, false});
    QCOMPARE(session.options().beamSize, RecognitionSession::kMaxBeamSize);
    session.setOptions({0, false});
    QCOMPARE(session.options().beamSize, 1);
}

QTEST_GUILESS_MAIN(RecognitionSessionTest)
#include "tst_recognitionsession.moc"
