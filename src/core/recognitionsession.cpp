#include "recognitionsession.h"

#include "pcmformat.h"
#include "speechdecoder.h"

#include <QElapsedTimer>

RecognitionSession::RecognitionSession(Handlers handlers)
    : m_handlers(std::move(handlers))
    , m_segmenter({
          [this]{ return partialAllowed(); },
          [this](const QByteArray& pcm){ return decodePartial(pcm); },
          [this](const QByteArray& pcm, int voicedMs){ decodeFinal(pcm, voicedMs); },
      })
{
}

void RecognitionSession::setDecoder(SpeechDecoder* decoder)
{
    m_segmenter.discardUtterance();
    m_context.clear();
    m_failureReported = false;
    m_decoder = decoder;
}

void RecognitionSession::setLanguage(const QString& setting)
{
    m_language.setSetting(setting);
}

void RecognitionSession::setVocabulary(const QStringList& terms)
{
    m_vocabulary.clear();
    for (const QString& term : terms) {
        const QString next = m_vocabulary.isEmpty() ? term : QStringLiteral(", ") + term;
        if (m_vocabulary.size() + next.size() >= kMaxVocabularyChars)
            break;
        m_vocabulary += next;
    }
    if (!m_vocabulary.isEmpty())
        m_vocabulary += QLatin1Char('.');
}

void RecognitionSession::setOptions(const DecodeOptions& options)
{
    m_options = options;
    m_options.beamSize = qBound(1, options.beamSize, kMaxBeamSize);
    if (!m_options.useContext)
        m_context.clear();
}

void RecognitionSession::push(const QByteArray& pcm)
{
    if (m_decoder)
        m_segmenter.push(pcm);
}

void RecognitionSession::endSession()
{
    m_segmenter.endSession();
    m_context.clear();         // the next session may be in another document
    m_language.endSession();   // ...or in another language
    m_failureReported = false;
}

bool RecognitionSession::partialAllowed() const
{
    if (!m_handlers.lagMs)
        return true;
    const int lag = m_handlers.lagMs();
    return lag >= 0 && lag <= kMaxPartialLagMs;
}

// Returns the decode time in ms, which spaces the segmenter's partials.
int RecognitionSession::decodePartial(const QByteArray& pcm)
{
    QElapsedTimer cost;
    cost.start();
    const std::optional<QString> text = decode(pcm, /*partial*/ true, 0);
    if (!text)
        reportFailure();
    else if (!text->isEmpty() && m_handlers.partial)
        m_handlers.partial(*text);
    return int(cost.elapsed());
}

void RecognitionSession::decodeFinal(const QByteArray& pcm, int voicedMs)
{
    const std::optional<QString> text = decode(pcm, /*partial*/ false, voicedMs);
    // Even with no text: its partials may be on screen, and this ends them.
    if (m_handlers.final)
        m_handlers.final(text.value_or(QString()));
    // After the final, so the failure is what the user is left looking at.
    if (!text)
        reportFailure();
    else if (!text->isEmpty())
        rememberContext(*text);
}

void RecognitionSession::reportFailure()
{
    if (m_failureReported || !m_handlers.failed)
        return;
    m_failureReported = true;
    m_handlers.failed();
}

// `partial`: a quick preview; otherwise the final text, for an utterance with
// `voicedMs` of speech.  Empty when nothing was said, nullopt if decoding failed.
std::optional<QString> RecognitionSession::decode(const QByteArray& pcm, bool partial, int voicedMs)
{
    const qsizetype n = pcm.size() / PcmFormat::kBytesPerSample;
    if (n <= 0 || !m_decoder)
        return QString();

    std::vector<float> samples(static_cast<size_t>(n));
    for (qsizetype i = 0; i < n; ++i)
        samples[size_t(i)] = PcmFormat::sampleAt(pcm.constData(), i);

    SpeechDecoder::Request request;
    request.preview  = partial;
    // Beam search only for finals: partials are a throwaway preview, and
    // decoding them quickly is what keeps the recognizer from falling behind.
    request.beamSize = partial ? 1 : m_options.beamSize;
    request.language = chooseLanguage(samples, partial, voicedMs);
    request.prompt   = m_vocabulary;
    if (m_options.useContext && !m_context.isEmpty()) {
        if (!request.prompt.isEmpty())
            request.prompt += QLatin1Char(' ');
        request.prompt += m_context;
    }

    return m_decoder->transcribe(samples, request);
}

// The language for this decode (see LanguagePolicy): a code, or "auto" to let
// the decoder detect when nothing is known yet.
QString RecognitionSession::chooseLanguage(const std::vector<float>& samples,
                                           bool partial, int voicedMs)
{
    if (!m_decoder->isMultilingual())
        return QStringLiteral("en");   // English-only model
    QString lang;
    if (partial || !m_language.needsDetection()) {
        lang = m_language.current();
    } else {
        const SpeechDecoder::Detection d = m_decoder->detectLanguage(samples);
        lang = m_language.chooseForFinal(d.language, d.probability, voicedMs);
    }
    return lang.isEmpty() ? QStringLiteral("auto") : lang;
}

// Keep the session's most recent text, cut at a word boundary, to prompt the
// next decode: the decoder then continues the same sentence, names and style
// instead of starting each utterance cold.
void RecognitionSession::rememberContext(const QString& text)
{
    if (!m_options.useContext)
        return;
    m_context = m_context.isEmpty() ? text : m_context + QLatin1Char(' ') + text;
    if (m_context.size() > kMaxContextChars) {
        const qsizetype cut   = m_context.size() - kMaxContextChars;
        const qsizetype space = m_context.indexOf(QLatin1Char(' '), cut);
        m_context = m_context.mid(space >= 0 ? space + 1 : cut);
    }
}
