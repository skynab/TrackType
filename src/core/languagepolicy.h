#pragma once

#include <QString>

// ─────────────────────────────────────────────────────────────────────────────
//  LanguagePolicy — which language whisper decodes each utterance in.
//
//  With a fixed setting ("en", "fr", ...) that is simply the setting.
//
//  With "auto", asking whisper to detect the language on every decode is both
//  unreliable and slow: a one-word utterance gives it little to go on, the
//  live preview can flip languages mid-sentence, and each detection is an
//  extra pass through the encoder (in the dictation eval it made processing
//  73% slower).  Instead the language is detected for the session's first
//  final text and locked once an utterance has enough speech and a clear
//  winner; previews and later utterances use the locked language.  Before the
//  lock, a short or uncertain detection falls back to the previous session's
//  language.  The lock ends with the session, since the next one may be in
//  another language; the previous session's language is kept as the fallback.
//
//  Pure logic, testable headless.
// ─────────────────────────────────────────────────────────────────────────────
class LanguagePolicy
{
public:
    // Lock once an utterance has this much speech and a winner this likely.
    // In the eval, English scored ≥ 0.97 for every utterance of 1 s or more.
    static constexpr int   kLockMinVoicedMs    = 1000;
    static constexpr float kLockMinProbability = 0.5f;
    // Below the lock thresholds, still use a detection this confident.
    static constexpr float kTrustProbability   = 0.8f;

    // "auto" or a whisper language code.  Changing it ends any lock.
    void setSetting(const QString& setting);
    QString setting() const { return m_setting; }
    bool isAuto() const;

    // The language to decode with when no detection is run: the fixed setting,
    // this session's locked language, else the previous session's; empty if
    // nothing is known yet (the caller then lets whisper detect).
    QString current() const;

    // Whether a final should run detection first: auto and not locked.
    bool needsDetection() const;

    // Final text: given whisper's best guess and its probability for an
    // utterance with `voicedMs` of speech, the language to decode it in.
    // Locks the session when the evidence is strong enough.
    QString chooseForFinal(const QString& detected, float probability, int voicedMs);

    bool isLocked() const { return !m_locked.isEmpty(); }

    // A dictation session ended: drop the lock, remember its language.
    void endSession();

private:
    QString m_setting  = QStringLiteral("en");
    QString m_locked;     // this session's language (auto only)
    QString m_previous;   // last locked language, the fallback
};
