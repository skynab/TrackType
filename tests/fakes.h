#pragma once

#include <QByteArray>
#include <QList>
#include <QStringList>
#include <QTextBoundaryFinder>

#include "pcmsource.h"
#include "sttengine.h"
#include "textsink.h"

// Stand-ins for the microphone, the recognizer and the focused window, so the
// dictation session and the app around it are tested without audio hardware,
// a speech model or another app to type into.

class FakeSource : public PcmSource
{
public:
    bool    failToOpen = false;
    int     starts = 0;
    QByteArray lastRead;   // read, and sent, as stop() closes the input
    QString device;   // the last setInputDevice()
    QList<AudioInputDevice> devices;   // what inputDevices() lists

    bool isCapturing() const override { return m_capturing; }
    QList<AudioInputDevice> inputDevices() const override { return devices; }
    void setInputDevice(const QString& id) override { device = id; }
    void start() override
    {
        ++starts;
        if (failToOpen) {
            emit captureError(QStringLiteral("No microphone found."));
            return;
        }
        m_capturing = true;
    }
    void stop() override
    {
        if (m_capturing && !lastRead.isEmpty())
            emit bufferReady(lastRead);
        const bool was = m_capturing;
        m_capturing = false;
        if (was)
            emit levelChanged(0);
    }
    // What the real one does when the microphone is unplugged.
    void unplug()
    {
        stop();
        emit captureError(QStringLiteral("The microphone was disconnected."));
    }

private:
    bool m_capturing = false;
};

class FakeEngine : public SttEngine
{
public:
    QString           loadedPath;
    int               loads = 0;
    QStringList       languages;   // every setLanguage()
    QList<QStringList> vocabularies;   // every setVocabulary()
    QList<QByteArray> fed;
    int               stops = 0;

    void loadModel(const QString& path) override { m_loaded = false; loadedPath = path; ++loads; }
    void setLanguage(const QString& lang) override { languages << lang; }
    void setVocabulary(const QStringList& terms) override { vocabularies << terms; }
    bool isModelLoaded() const override { return m_loaded; }
    bool isRunning() const override     { return m_running; }

    void start() override { m_running = m_loaded; }
    void stop() override  { m_running = false; ++stops; }
    void feedAudio(const QByteArray& pcm) override { if (m_running) fed << pcm; }

    // What the real engine does when loading finishes.
    void finishLoading() { m_loaded = true; emit modelLoaded(); }
    // What the real engine does once the session stop() ended is flushed:
    // its last finalTranscript(), if any, was emitted before this.
    void finishStopping() { emit stopped(); }

private:
    bool m_loaded  = false;
    bool m_running = false;
};

// Records what reached the focused window, and the text it now holds.
class FakeSink : public TextSink
{
public:
    QStringList   ops;
    QString       text;
    InjectionMode mode = InjectionMode::Type;
    // Why nothing can be typed; empty: it can.  Each call then does nothing.
    QString       problem;
    // The same, but found out only by typing (typingProblem() does not know).
    QString       refusal;

    QString typingProblem() override { return problem; }
    QString prepare() override { return problem; }
    void setInjectionMode(InjectionMode m) override { mode = m; }

    QString typeText(const QString& t) override
    {
        if (!failure().isEmpty())
            return failure();
        ops << QStringLiteral("type:") + t;
        text += t;
        return {};
    }
    // Like a real editor, Backspace deletes a whole user-visible character
    // (grapheme cluster), not one UTF-16 code unit.
    QString sendBackspaces(int n) override
    {
        if (!failure().isEmpty())
            return failure();
        ops << QStringLiteral("bs:%1").arg(n);
        QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
        finder.toEnd();
        for (int i = 0; i < n && finder.position() > 0; ++i)
            finder.toPreviousBoundary();
        text.truncate(qMax<qsizetype>(finder.position(), 0));
        return {};
    }
    QString moveCursorLeft(int n) override
    {
        if (!failure().isEmpty())
            return failure();
        ops << QStringLiteral("left:%1").arg(n);
        return {};
    }

private:
    QString failure() const { return problem.isEmpty() ? refusal : problem; }
};
