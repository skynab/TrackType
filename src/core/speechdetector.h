#pragma once

#include <QByteArray>
#include <QList>
#include <vector>

#include "pcmformat.h"

// ─────────────────────────────────────────────────────────────────────────────
//  SpeechDetector — splits mono / 16 kHz / 16-bit PCM into fixed 20 ms frames
//  and marks each one as speech or not.
//
//  Frames are fixed so decisions do not depend on the size of the buffers the
//  audio backend happens to deliver.
//
//  The threshold follows the background: a frame is speech when its RMS is
//  well above the noise floor, estimated as the quietest frame of the last few
//  seconds (gaps between words keep that near the true background even while
//  someone talks).  A fixed threshold either misses a quiet or distant voice
//  or, with a fan or laptop running above it, never sees a pause at all, so
//  utterances only end at the length cap.
//
//  Until a full window of history exists, the old fixed threshold is used:
//  someone who starts talking at once would otherwise teach the detector that
//  their voice is the background.  Real speech has a near-silent moment within
//  a few seconds, and the adaptive threshold is also capped below normal voice
//  levels, so it cannot lock speech out.  History is kept across sessions: the
//  room and microphone rarely change between them.
//
//  No Qt Multimedia or whisper dependency, so it is testable headless.
// ─────────────────────────────────────────────────────────────────────────────
class SpeechDetector
{
public:
    static constexpr int kFrameMs    = 20;
    static constexpr int kFrameBytes = int(PcmFormat::bytesForMs(kFrameMs));   // 640

    struct Frame
    {
        QByteArray pcm;      // exactly kFrameBytes
        bool       speech;
        float      rms;
    };

    // Split `pcm` (any length) into frames and classify them.  A trailing
    // partial frame is held until the next call.
    QList<Frame> push(const QByteArray& pcm);

    // Current speech threshold (RMS, 0..1).
    float threshold() const;

    // Drop a held partial frame (between sessions), keeping the noise history.
    void discardPending() { m_partial.clear(); }

    // Forget buffered bytes and noise history.
    void reset();

    // Tunables (public for tests and documentation).
    static constexpr float kDefaultThreshold = 0.015f;  // until history exists
    static constexpr float kMinThreshold     = 0.005f;  // quiet room floor
    static constexpr float kMaxThreshold     = 0.08f;   // never above a normal voice
    static constexpr float kNoiseRatio       = 3.0f;    // ≈ 9.5 dB above the floor
    static constexpr int   kHistoryFrames    = 150;     // 3 s of noise history
    static constexpr int   kMinHistoryFrames = kHistoryFrames;   // adapt once full
    static constexpr float kDigitalSilence   = 1e-5f;   // below this: no noise information

private:
    QByteArray         m_partial;
    std::vector<float> m_history;   // ring of recent frame RMS values
    int                m_next = 0;  // ring write position once full
};
