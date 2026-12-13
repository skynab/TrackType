#include "languagepolicy.h"

void LanguagePolicy::setSetting(const QString& setting)
{
    const QString s = setting.isEmpty() ? QStringLiteral("auto") : setting;
    if (s != m_setting)
        m_locked.clear();
    m_setting = s;
}

bool LanguagePolicy::isAuto() const
{
    return m_setting == QLatin1String("auto");
}

QString LanguagePolicy::current() const
{
    if (!isAuto())
        return m_setting;
    return m_locked.isEmpty() ? m_previous : m_locked;
}

bool LanguagePolicy::needsDetection() const
{
    return isAuto() && m_locked.isEmpty();
}

QString LanguagePolicy::chooseForFinal(const QString& detected, float probability, int voicedMs)
{
    if (!needsDetection())
        return current();
    if (detected.isEmpty())
        return m_previous;   // detection failed: fall back (may be empty)
    if (voicedMs >= kLockMinVoicedMs && probability >= kLockMinProbability) {
        m_locked = detected;
        return detected;
    }
    if (probability >= kTrustProbability || m_previous.isEmpty())
        return detected;
    return m_previous;
}

void LanguagePolicy::endSession()
{
    if (!m_locked.isEmpty())
        m_previous = m_locked;
    m_locked.clear();
}
