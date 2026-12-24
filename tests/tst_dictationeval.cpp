#include <QtTest>
#include <QDir>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QTextStream>
#include <QThread>

#include "pcmconverter.h"
#include "speechgate.h"
#include "threadedsttengine.h"
#include "whisperdecoder.h"
#include "testwav.h"
#include "wer.h"

// ─────────────────────────────────────────────────────────────────────────────
//  Dictation accuracy eval: word error rate over a folder of recorded clips.
//
//  Each clip is fed to WhisperSttEngine in small buffers, the way AudioCapture
//  delivers the live mic, so the engine's own VAD/segmentation decides where
//  utterances start and end.  The finalTranscripts are scored against the
//  reference text.  See tests/eval/README.md for how to record a clip set.
//
//  Environment:
//    TRACKTYPE_TEST_MODEL     ggml model to evaluate                  (required)
//    TRACKTYPE_EVAL_DIR       folder of name.wav + name.txt pairs     (required)
//    TRACKTYPE_EVAL_LANG      whisper language code                   (default en)
//    TRACKTYPE_EVAL_CHUNK_MS  size of each buffer fed to the engine   (default 20)
//    TRACKTYPE_EVAL_TAIL_MS   silence appended after each clip, i.e.
//                             how long the user waits before stopping (default 500)
//    TRACKTYPE_EVAL_REALTIME  1 = feed at wall-clock speed, so a model
//                             too slow for live use drops audio as it
//                             would in the app                        (default 0)
//    TRACKTYPE_EVAL_BEAM      beam size for final text, 1 = greedy  (default: engine's)
//    TRACKTYPE_EVAL_CONTEXT   1/0: prompt with the session's earlier text
//                                                                     (default: engine's)
//    TRACKTYPE_EVAL_GATE      drop utterances whose probability of speech, by the
//                             Silero model, is below this, e.g. 0.5   (default 0: none)
//    TRACKTYPE_EVAL_REPORT    write per-clip results to this TSV file
//    TRACKTYPE_EVAL_MAX_WER   fail if overall WER exceeds this, e.g. 0.15 or 15%
//
//  Without the two required variables the test is skipped.
// ─────────────────────────────────────────────────────────────────────────────

namespace {

constexpr int kBytesPerMs = PcmFormat::kBytesPerMs;

constexpr int kDrainTimeoutMs = 10 * 60 * 1000;

// Process events until pred() holds; false on timeout.  Lossless mode waits for
// every buffer, so this must add almost no latency of its own: QTest::qWaitFor
// sleeps 10 ms per check, and a blocking processEvents(WaitForMoreEvents) can
// miss a reply that was posted just before it was called.  Most buffers are
// done in microseconds (VAD only), so spin briefly, then sleep in 1 ms steps
// through decodes.
template <typename Pred>
bool waitUntil(Pred pred, int timeoutMs)
{
    QDeadlineTimer deadline(timeoutMs);
    QElapsedTimer spin;
    spin.start();
    for (;;) {
        QCoreApplication::processEvents(QEventLoop::AllEvents);
        if (pred())
            return true;
        if (deadline.hasExpired())
            return false;
        if (spin.elapsed() < 2)
            QThread::yieldCurrentThread();
        else
            QThread::msleep(1);
    }
}

int envInt(const char* name, int fallback)
{
    bool ok = false;
    const int v = qEnvironmentVariableIntValue(name, &ok);
    return ok ? v : fallback;
}

QString oneLine(QString s)
{
    s.replace(QLatin1Char('\t'), QLatin1Char(' '));
    s.replace(QLatin1Char('\r'), QLatin1Char(' '));
    s.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return s.simplified();
}

QString percent(double rate)
{
    return QString::number(rate * 100.0, 'f', 1) + QLatin1Char('%');
}

QString counts(const Wer::Score& s)
{
    return QStringLiteral("S %1, D %2, I %3 / %4 words")
        .arg(s.substitutions).arg(s.deletions).arg(s.insertions).arg(s.referenceWords);
}

// A WhisperDecoder that is not asked about utterances without a voice in them.
class GatedDecoder : public SpeechDecoder
{
public:
    GatedDecoder(std::unique_ptr<SpeechDecoder> decoder, std::unique_ptr<SpeechGate> gate,
                 float threshold)
        : m_decoder(std::move(decoder)), m_gate(std::move(gate)), m_threshold(threshold) {}

    bool isMultilingual() const override { return m_decoder->isMultilingual(); }
    Detection detectLanguage(const std::vector<float>& samples) override
    {
        return m_decoder->detectLanguage(samples);
    }
    std::optional<QString> transcribe(const std::vector<float>& samples,
                                      const Request& request) override
    {
        if (m_gate->speechProbability(samples) < m_threshold)
            return QString();
        return m_decoder->transcribe(samples, request);
    }

private:
    std::unique_ptr<SpeechDecoder> m_decoder;
    std::unique_ptr<SpeechGate>    m_gate;
    float                          m_threshold;
};

struct ClipResult
{
    QString        name;
    QString        reference;
    QString        hypothesis;
    QStringList    segments;       // one per finalTranscript with text
    Wer::Alignment wer;
    int            audioMs = 0;    // clip + tail silence
    qint64         wallMs  = 0;
    qint64         stopLatencyMs = 0;   // stop() → stopped(): last text is in
    int            droppedMs = 0;
};

} // namespace

class DictationEval : public QObject
{
    Q_OBJECT

private slots:
    void evaluateClips();
};

void DictationEval::evaluateClips()
{
    const QString model   = qEnvironmentVariable("TRACKTYPE_TEST_MODEL");
    const QString dirPath = qEnvironmentVariable("TRACKTYPE_EVAL_DIR");
    if (model.isEmpty() || !QFile::exists(model))
        QSKIP("TRACKTYPE_TEST_MODEL not set/found - skipping dictation eval.");
    if (dirPath.isEmpty() || !QDir(dirPath).exists())
        QSKIP("TRACKTYPE_EVAL_DIR not set/found - skipping dictation eval.");

    QString lang = qEnvironmentVariable("TRACKTYPE_EVAL_LANG");
    if (lang.isEmpty())
        lang = QStringLiteral("en");
    const int  chunkMs  = qBound(5, envInt("TRACKTYPE_EVAL_CHUNK_MS", 20), 1000);
    const int  tailMs   = qBound(0, envInt("TRACKTYPE_EVAL_TAIL_MS", 500), 10000);
    const bool realtime = envInt("TRACKTYPE_EVAL_REALTIME", 0) != 0;
    const int  chunkBytes = chunkMs * kBytesPerMs;

    // ── Collect clips ────────────────────────────────────────────────────────
    struct Clip { QString name; QString reference; QByteArray pcm; };
    QList<Clip> clips;
    QStringList problems;

    const QDir dir(dirPath);
    const QFileInfoList wavs =
        dir.entryInfoList({ QStringLiteral("*.wav") }, QDir::Files, QDir::Name);
    for (const QFileInfo& fi : wavs) {
        const QString name = fi.completeBaseName();
        QFile txt(dir.filePath(name + QStringLiteral(".txt")));
        if (!txt.open(QIODevice::ReadOnly)) {
            problems << QStringLiteral("%1: no %1.txt reference next to it").arg(name);
            continue;
        }
        const TestWav wav = TestWav::read(fi.filePath());
        if (!wav.ok()) {
            problems << QStringLiteral("%1: %2").arg(name, wav.error);
            continue;
        }
        // Clips in another format go through the same converter AudioCapture
        // uses for devices that will not deliver 16 kHz mono 16-bit.
        QByteArray pcm = wav.pcm;
        if (!wav.isSttFormat()) {
            PcmConverter::SampleFormat sf;
            if (wav.formatTag == 1 && wav.bitsPerSample == 8)
                sf = PcmConverter::SampleFormat::UInt8;
            else if (wav.formatTag == 1 && wav.bitsPerSample == 16)
                sf = PcmConverter::SampleFormat::Int16;
            else if (wav.formatTag == 1 && wav.bitsPerSample == 32)
                sf = PcmConverter::SampleFormat::Int32;
            else if (wav.formatTag == 3 && wav.bitsPerSample == 32)
                sf = PcmConverter::SampleFormat::Float;
            else {
                problems << QStringLiteral("%1: is %2; supported are 8/16/32-bit integer and "
                                           "32-bit float PCM (ffmpeg -i in.wav -ar 16000 -ac 1 "
                                           "-c:a pcm_s16le out.wav)")
                                .arg(name, wav.describeFormat());
                continue;
            }
            if (wav.sampleRate <= 0 || wav.channels <= 0) {
                problems << QStringLiteral("%1: invalid format %2").arg(name, wav.describeFormat());
                continue;
            }
            PcmConverter conv;
            conv.configure(wav.sampleRate, wav.channels, sf);
            pcm = conv.convert(wav.pcm);
            qInfo().noquote() << QStringLiteral("[%1] converted from %2")
                                     .arg(name, wav.describeFormat());
        }
        clips.append({ name, QString::fromUtf8(txt.readAll()).trimmed(), pcm });
    }
    for (const QString& p : problems)
        qWarning().noquote() << "Skipped clip -" << p;
    QVERIFY2(!clips.isEmpty(),
             qPrintable(QStringLiteral("no usable clips in %1").arg(dirPath)));

    // ── Engine, configured like the app ──────────────────────────────────────
    QStringList finals;
    QStringList errors;
    int stops = 0;
    bool gateOk = true;
    const QString gateSetting = qEnvironmentVariable("TRACKTYPE_EVAL_GATE", QStringLiteral("0"));
    const float gate = gateSetting.toFloat(&gateOk);
    QVERIFY2(gateOk && gate >= 0 && gate <= 1, "TRACKTYPE_EVAL_GATE is not a number from 0 to 1");
    // As WhisperSttEngine, apart from the gate.
    ThreadedSttEngine engine([gate](const QString& path) -> std::unique_ptr<SpeechDecoder> {
        std::unique_ptr<SpeechDecoder> decoder = WhisperDecoder::load(path);
        if (!decoder || gate <= 0)
            return decoder;
        auto voice = SpeechGate::load(QStringLiteral(TT_VAD_MODEL));
        if (!voice)
            return nullptr;
        return std::make_unique<GatedDecoder>(std::move(decoder), std::move(voice), gate);
    });
    connect(&engine, &SttEngine::stopped, &engine, [&]{ ++stops; });
    connect(&engine, &SttEngine::finalTranscript, &engine,
            [&](const QString& t){ if (!t.isEmpty()) finals << t; });
    connect(&engine, &SttEngine::errorOccurred, &engine,
            [&](const QString& m){ errors << m; });
    connect(&engine, &SttEngine::modelLoadFailed, &engine,
            [&](const QString& m){ errors << m; });

    engine.setLanguage(lang);
    engine.setVocabulary(qEnvironmentVariable("TRACKTYPE_EVAL_VOCABULARY")
                             .split(QLatin1Char(','), Qt::SkipEmptyParts));
    DecodeOptions decode = engine.decodeOptions();
    decode.beamSize   = qBound(1, envInt("TRACKTYPE_EVAL_BEAM", decode.beamSize), 8);
    decode.useContext = envInt("TRACKTYPE_EVAL_CONTEXT", decode.useContext ? 1 : 0) != 0;
    engine.setDecodeOptions(decode);
    engine.loadModel(model);
    QVERIFY2(QTest::qWaitFor([&]{ return engine.isModelLoaded() || !errors.isEmpty(); },
                             120000),
             "model did not load in time");
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join(QStringLiteral("; "))));

    // Feed `pcm` in chunkMs buffers.  Realtime: a buffer is handed over once the
    // wall clock reaches the end of the audio it holds, as a mic would deliver
    // it.  Lossless: each buffer once the engine has finished the previous one,
    // so nothing is dropped and no partial preview is skipped for being behind
    // (as on a machine fast enough to keep up).  Returns false if the engine
    // stopped draining its queue.
    auto feed = [&](const QByteArray& pcm, const QElapsedTimer& clock, qint64& fedMs) {
        for (int off = 0; off < pcm.size(); off += chunkBytes) {
            const QByteArray buf = pcm.mid(off, chunkBytes);
            fedMs += buf.size() / kBytesPerMs;
            if (realtime) {
                const qint64 wait = fedMs - clock.elapsed();
                if (wait > 0)
                    QTest::qWait(int(wait));
                else
                    QCoreApplication::processEvents();
            } else if (!waitUntil([&]{ return engine.queuedMs() == 0; }, kDrainTimeoutMs)) {
                return false;
            }
            engine.feedAudio(buf);
        }
        return true;
    };

    // ── Run each clip as one start → speak → wait → stop dictation session ──
    const QByteArray tail(tailMs * kBytesPerMs, '\0');
    QList<ClipResult> results;
    Wer::Score total;
    qint64 totalAudioMs = 0, totalWallMs = 0, totalDroppedMs = 0, maxStopLatencyMs = 0;
    int clippedStarts = 0, clippedEnds = 0;

    for (const Clip& clip : clips) {
        finals.clear();
        const int droppedBefore = engine.droppedMs();

        engine.start();
        QVERIFY(engine.isRunning());

        QElapsedTimer clock;
        clock.start();
        qint64 fedMs = 0;
        QVERIFY2(feed(clip.pcm, clock, fedMs) && feed(tail, clock, fedMs),
                 "recognizer stopped draining its queue");
        // Stop as the user would; the engine processes what is queued, flushes
        // the open utterance, and only then reports stopped().
        const qint64 stopAt = clock.elapsed();
        const int stopsBefore = stops;
        engine.stop();
        QVERIFY2(waitUntil([&]{ return stops > stopsBefore; }, kDrainTimeoutMs),
                 "engine did not report stopped() in time");
        const qint64 wallMs = clock.elapsed();

        ClipResult r;
        r.name       = clip.name;
        r.reference  = clip.reference;
        r.hypothesis = finals.join(QLatin1Char(' ')).simplified();
        r.segments   = finals;
        r.wer        = Wer::align(r.reference, r.hypothesis);
        r.audioMs    = int(fedMs);
        r.wallMs     = wallMs;
        r.stopLatencyMs = wallMs - stopAt;
        r.droppedMs  = engine.droppedMs() - droppedBefore;
        results.append(r);

        total          += r.wer.score;
        totalAudioMs   += r.audioMs;
        totalWallMs    += r.wallMs;
        totalDroppedMs += r.droppedMs;
        maxStopLatencyMs = qMax(maxStopLatencyMs, r.stopLatencyMs);
        // Diff tokens never contain spaces, so the first/last token is the
        // alignment of the first/last reference word.  A deletion there is the
        // signature of the VAD starting late or the session ending early.
        if (r.wer.diff.section(QLatin1Char(' '), 0, 0).startsWith(QLatin1String("[-")))
            ++clippedStarts;
        if (r.wer.diff.section(QLatin1Char(' '), -1).startsWith(QLatin1String("[-")))
            ++clippedEnds;

        QString line = QStringLiteral("[%1] WER %2  (%3)  audio %4 s  %5 segment(s)")
            .arg(r.name, percent(r.wer.score.rate()), counts(r.wer.score))
            .arg(r.audioMs / 1000.0, 0, 'f', 1).arg(r.segments.size());
        line += realtime ? QStringLiteral("  dropped %1 ms").arg(r.droppedMs)
                         : QStringLiteral("  RTF %1").arg(double(r.wallMs) / qMax(1, r.audioMs), 0, 'f', 2);
        line += QStringLiteral("  done %1 ms after stop").arg(r.stopLatencyMs);
        qInfo().noquote() << line;
        qInfo().noquote() << "    ref: " << oneLine(r.reference);
        // " | " marks where the engine ended one utterance and began the next:
        // each piece was decoded without the others, and the app types each as
        // its own segment.
        qInfo().noquote() << "    hyp: " << oneLine(r.segments.join(QStringLiteral(" | ")));
        if (r.wer.score.errors() > 0)
            qInfo().noquote() << "    diff:" << r.wer.diff;
        for (const QString& e : errors)
            qWarning().noquote() << "    engine error:" << e;
        errors.clear();
    }

    // ── Summary ──────────────────────────────────────────────────────────────
    qInfo().noquote() << QStringLiteral(
        "=== %1 clips | model %2 | lang %3 | beam %4 | context %5 | gate %9 | %6 ms buffers | "
        "%7 ms tail | %8 ===")
        .arg(results.size()).arg(QFileInfo(model).fileName(), lang)
        .arg(decode.beamSize)
        .arg(decode.useContext ? QStringLiteral("on") : QStringLiteral("off"))
        .arg(chunkMs).arg(tailMs)
        .arg(realtime ? QStringLiteral("realtime") : QStringLiteral("lossless"))
        .arg(gate > 0 ? gateSetting : QStringLiteral("off"));
    qInfo().noquote() << QStringLiteral("Overall WER %1  (%2)")
        .arg(percent(total.rate()), counts(total));
    qInfo().noquote() << QStringLiteral("First word lost in %1 clip(s), last word lost in %2 clip(s)")
        .arg(clippedStarts).arg(clippedEnds);
    qInfo().noquote() << QStringLiteral("Last text arrived at most %1 ms after stopping")
        .arg(maxStopLatencyMs);
    if (realtime) {
        qInfo().noquote() << QStringLiteral("Audio dropped by the engine: %1 ms of %2 s")
            .arg(totalDroppedMs).arg(totalAudioMs / 1000.0, 0, 'f', 1);
    } else {
        qInfo().noquote() << QStringLiteral(
            "Processing took %1 s for %2 s of audio (real-time factor %3, never "
            "behind; the live app skips previews to keep up, so check "
            "TRACKTYPE_EVAL_REALTIME=1 for drops and lag)")
            .arg(totalWallMs / 1000.0, 0, 'f', 1).arg(totalAudioMs / 1000.0, 0, 'f', 1)
            .arg(double(totalWallMs) / qMax<qint64>(1, totalAudioMs), 0, 'f', 2);
    }

    // ── Optional TSV report, for comparing runs (models, settings, branches) ─
    const QString reportPath = qEnvironmentVariable("TRACKTYPE_EVAL_REPORT");
    if (!reportPath.isEmpty()) {
        QFile out(reportPath);
        QVERIFY2(out.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text),
                 qPrintable(QStringLiteral("cannot write %1").arg(reportPath)));
        QTextStream ts(&out);   // UTF-8, the Qt 6 default
        ts << "clip\twords\tsub\tdel\tins\twer\tsegments\taudio_s\twall_s\tstop_latency_ms\tdropped_ms"
              "\treference\thypothesis\n";
        auto row = [&](const QString& name, const Wer::Score& s, qsizetype segments,
                       qint64 audioMs, qint64 wallMs, qint64 stopLatencyMs, qint64 droppedMs,
                       const QString& ref, const QString& hyp) {
            ts << name << '\t' << s.referenceWords << '\t' << s.substitutions << '\t'
               << s.deletions << '\t' << s.insertions << '\t'
               << QString::number(s.rate(), 'f', 4) << '\t' << segments << '\t'
               << QString::number(audioMs / 1000.0, 'f', 2) << '\t'
               << QString::number(wallMs / 1000.0, 'f', 2) << '\t'
               << stopLatencyMs << '\t' << droppedMs << '\t' << oneLine(ref) << '\t' << oneLine(hyp) << '\n';
        };
        qsizetype totalSegments = 0;
        for (const ClipResult& r : results) {
            row(r.name, r.wer.score, r.segments.size(), r.audioMs, r.wallMs, r.stopLatencyMs,
                r.droppedMs,
                r.reference, r.segments.join(QStringLiteral(" | ")));
            totalSegments += r.segments.size();
        }
        row(QStringLiteral("TOTAL"), total, totalSegments, totalAudioMs, totalWallMs,
            maxStopLatencyMs, totalDroppedMs, {}, {});
        qInfo().noquote() << "Report written to" << QDir::toNativeSeparators(reportPath);
    }

    QVERIFY2(problems.isEmpty(),
             qPrintable(QStringLiteral("%1 clip(s) could not be evaluated:\n  %2")
                            .arg(problems.size()).arg(problems.join(QStringLiteral("\n  ")))));

    QString maxWer = qEnvironmentVariable("TRACKTYPE_EVAL_MAX_WER").trimmed();
    if (!maxWer.isEmpty()) {
        const bool pct = maxWer.endsWith(QLatin1Char('%'));
        if (pct)
            maxWer.chop(1);
        bool ok = false;
        const double limit = maxWer.toDouble(&ok) / (pct ? 100.0 : 1.0);
        QVERIFY2(ok, "TRACKTYPE_EVAL_MAX_WER is not a number");
        QVERIFY2(total.rate() <= limit,
                 qPrintable(QStringLiteral("overall WER %1 exceeds the %2 limit")
                                .arg(percent(total.rate()), percent(limit))));
    }
}

int main(int argc, char** argv)
{
    // A slow model over a large clip set takes far longer than QtTest's
    // 5-minute per-function watchdog, which would kill the run.
    if (qEnvironmentVariableIsEmpty("QTEST_FUNCTION_TIMEOUT"))
        qputenv("QTEST_FUNCTION_TIMEOUT", "86400000");   // 24 h
    QCoreApplication app(argc, argv);
    DictationEval eval;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&eval, argc, argv);
}

#include "tst_dictationeval.moc"
