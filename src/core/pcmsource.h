#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

// ─────────────────────────────────────────────────────────────────────────────
//  PcmSource — a stream of pipeline-format PCM (pcmformat.h) that can be
//  started and stopped: what DictationController needs from the microphone.
//
//  AudioCapture is the real one.  Tests use a fake that emits buffers and
//  errors on demand, so the dictation session can be tested without a device.
// ─────────────────────────────────────────────────────────────────────────────
class PcmSource : public QObject
{
    Q_OBJECT
public:
    explicit PcmSource(QObject* parent = nullptr) : QObject(parent) {}
    ~PcmSource() override = default;

    virtual bool isCapturing() const = 0;

    // Capture from the input with this persisted id ("" = the system default).
    // While capturing, capture moves to it at once; otherwise the next start()
    // uses it.
    virtual void setInputDevice(const QString& id) = 0;

public slots:
    // Open the input.  On failure captureError() is emitted (before start()
    // returns) and isCapturing() stays false.  Idempotent.
    virtual void start() = 0;
    // Close the input.  Idempotent.
    virtual void stop() = 0;

signals:
    // Each buffer of audio in the pipeline format, in order.
    void bufferReady(const QByteArray& pcm);
    // Capture could not run.  `message` is human-readable for the UI.
    void captureError(const QString& message);
};
