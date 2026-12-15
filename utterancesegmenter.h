#pragma once

#include <QByteArray>
#include <functional>

#include "speechdetector.h"

// ─────────────────────────────────────────────────────────────────────────────
//  UtteranceSegmenter — turns the contiguous capture stream into utterances,
//  and decides when to preview one and when to finalize it.  The recognizer
//  (WhisperWorker) does the decoding through the handlers below.
//
//   * SpeechDetector marks 20 ms frames as speech against an adaptive noise
//     floor.  The 300 ms before speech is detected is kept as a lead-in, so a
//     soft first sound below the threshold is not cut off.
//   * While speech continues, the growing utterance is handed to partial()
//     periodically (a live preview that may change).
//   * After a short run of silence, or at the length cap, the utterance goes
//     to final() once, and the buffer starts over.  Blips (a click, a bump)
//     are dropped instead: the recognizer would only invent text for them.
//   * endSession() finalizes an utterance still open when dictation stops,
//     rather than carrying it into the next session.
//
//  Keeping up: a decode can take a while, and audio queues up meanwhile.
//  Partials are only a preview, so they are skipped while partialAllowed()
//  says no (the recognizer is behind or the session is ending); a skipped
//  partial stays due and runs as soon as it is allowed.  They are also spaced
//  by at least twice the last partial's decode time, so previews never take
//  more than about half the CPU: every 0.8 s of speech on a fast machine or a
//  small model, less often with a larger model on a slower CPU, instead of
//  the final text lagging.
//
//  Pure logic on top of SpeechDetector (no whisper, no threads), so it is
//  testable headless with synthetic audio.
// ─────────────────────────────────────────────────────────────────────────────
class UtteranceSegmenter
{
public:
    struct Handlers
    {
        // Whether a partial may be decoded now.  Unset: always.
        std::function<bool()> partialAllowed;
        // Preview the utterance so far (mono / 16 kHz / 16-bit PCM).  Returns
        // how long that took in ms, which spaces the next partial.
        std::function<int(const QByteArray& pcm)> partial;
        // The finished utterance, and how much of it was speech.
        std::function<void(const QByteArray& pcm, int voicedMs)> final;
    };

    explicit UtteranceSegmenter(Handlers handlers);

    // A buffer of contiguous pipeline-format PCM, any length.
    void push(const QByteArray& pcm);

    // Dictation stopped: finalize the open utterance, if any, and drop the
    // lead-in and any held partial frame.  The noise history is kept: the
    // next session is most likely in the same room.
    void endSession();

    // Drop the open utterance without finalizing it (e.g. a new model).
    void discardUtterance();

    bool inSpeech() const          { return m_inSpeech; }
    int  utteranceMs() const;
    int  partialIntervalMs() const { return m_partialIntervalMs; }

    // Tunables (public for tests and documentation).
    // Trailing silence that ends an utterance.  0.7 s split sentences at
    // commas and breaths; 1.0 s had the fewest errors in the dictation eval
    // (1.2 s was no better).  Stopping dictation finalizes at once regardless.
    static constexpr int kFinalizeSilenceMs    = 1000;
    static constexpr int kPreRollMs            = 300;    // lead-in kept before speech
    static constexpr int kMinVoicedMs          = 100;    // less speech: a click, not words
    static constexpr int kMinUtteranceMs       = 300;    // ignore sub-blips
    static constexpr int kMaxUtteranceMs       = 20000;  // finalize past this regardless
    static constexpr int kPartialIntervalMs    = 800;    // min gap between partials
    static constexpr int kMaxPartialIntervalMs = 10000;  // cap for slow models

private:
    void pushFrame(const SpeechDetector::Frame& frame);
    void finalizeUtterance();

    Handlers       m_handlers;
    SpeechDetector m_detector;
    QByteArray     m_preRoll;          // recent idle audio, the next lead-in
    QByteArray     m_utter;            // current utterance PCM (contiguous)
    bool           m_inSpeech       = false;
    int            m_silenceMs      = 0;
    int            m_voicedMs       = 0;   // speech frames in the current utterance
    int            m_msSincePartial = 0;
    int            m_partialIntervalMs = kPartialIntervalMs;   // adapts to decode cost
};
