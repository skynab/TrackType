#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>
#include <vector>

#include "languagepolicy.h"
#include "utterancesegmenter.h"

class SpeechDecoder;

// How utterances are decoded; tests/tst_dictationeval can override both to
// compare.
//
// Beam search for the final text was never worse than greedy in the eval and
// was somewhat better with background noise, for ~4% more CPU and ~0.3 s more
// before the last text after stopping.  Prompting with the session's earlier
// text made casing more consistent but sometimes copied words from the
// previous utterance into the next, so it is off.
struct DecodeOptions
{
    int  beamSize   = 5;       // final text only; 1 = greedy
    bool useContext = false;   // prompt each decode with this session's earlier text
};

// ─────────────────────────────────────────────────────────────────────────────
//  RecognitionSession — speech recognition from the PCM stream to text, over
//  any SpeechDecoder: what to decode and when, in which language, with which
//  prompt.
//
//      PCM ─→ UtteranceSegmenter ─┬─ partial → decoder (greedy, preview) → partial()
//                                 └─ final   → decoder (beam, language    → final()
//                                              detection, prompt)
//
//   * Language: LanguagePolicy picks it (fixed, or detected and locked per
//     session); an English-only model always decodes English.
//   * Prompt: the user's vocabulary, so names are spelled as listed.  With
//     DecodeOptions::useContext, then the session's recent final text, cut at a
//     word boundary, so the decoder continues the same sentence.
//   * Keeping up: a partial is skipped while the caller is behind by more than
//     kMaxPartialLagMs or ending the session (lagMs()), since only the final
//     text matters then.
//   * A failed decode is reported once per session, not once per utterance.
//
//  No threads and no whisper: ThreadedSttEngine runs it on its own thread
//  (over a WhisperDecoder in the app); tests run it over a fake decoder with
//  synthetic audio.
// ─────────────────────────────────────────────────────────────────────────────
class RecognitionSession
{
public:
    struct Handlers
    {
        // How far behind the caller is, in ms of audio queued beyond the buffer
        // being pushed; -1 while the session is ending.  Unset: never behind.
        std::function<int()> lagMs;
        // A preview of the utterance in progress; the next one replaces it.
        std::function<void(const QString& text)> partial;
        // The finished utterance's text.  Called once for every utterance
        // decoded, even with nothing to type (only noise, or the decode failed):
        // empty then, so the caller can drop the utterance's partials.
        std::function<void(const QString& text)> final;
        // A decode failed (first time this session only).  For a final's
        // decode, called after final().
        std::function<void()> failed;
    };

    explicit RecognitionSession(Handlers handlers);
    // The segmenter's handlers point back here.
    RecognitionSession(const RecognitionSession&) = delete;
    RecognitionSession& operator=(const RecognitionSession&) = delete;

    // The model to decode with (borrowed), or nullptr while there is none:
    // audio is then ignored.  Drops the open utterance and the prompt context.
    void setDecoder(SpeechDecoder* decoder);
    bool hasDecoder() const { return m_decoder != nullptr; }

    // "auto" or a whisper language code (LanguagePolicy).
    void setLanguage(const QString& setting);

    // Names and terms to expect (SttEngine::setVocabulary): as many as fit in
    // kMaxVocabularyChars, from the first.
    void setVocabulary(const QStringList& terms);

    // The beam size is kept within [1, kMaxBeamSize].
    void setOptions(const DecodeOptions& options);
    DecodeOptions options() const { return m_options; }

    // A buffer of contiguous pipeline-format PCM.
    void push(const QByteArray& pcm);

    // Dictation stopped: decode the open utterance, then start clean (no
    // prompt context, no language lock, failures reported again).
    void endSession();

    static constexpr int kMaxPartialLagMs = 300;   // skip partials when further behind
    static constexpr int kMaxContextChars = 300;   // ≈ 70 tokens of earlier text as prompt
    // With the context, within the ~220 tokens whisper takes; names cost more
    // tokens than plain words.
    static constexpr int kMaxVocabularyChars = 400;
    static constexpr int kMaxBeamSize     = 8;

private:
    bool partialAllowed() const;
    int  decodePartial(const QByteArray& pcm);
    void decodeFinal(const QByteArray& pcm, int voicedMs);
    void reportFailure();
    std::optional<QString> decode(const QByteArray& pcm, bool partial, int voicedMs);
    QString chooseLanguage(const std::vector<float>& samples, bool partial, int voicedMs);
    void rememberContext(const QString& text);

    Handlers       m_handlers;
    SpeechDecoder* m_decoder = nullptr;
    LanguagePolicy m_language;        // fixed setting, or per-session detection
    DecodeOptions  m_options;
    QString        m_vocabulary;      // the user's terms, as a prompt
    QString        m_context;         // this session's recent final text
    bool           m_failureReported = false;
    UtteranceSegmenter m_segmenter;   // last: its handlers use the members above
};
