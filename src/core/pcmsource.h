#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>

// One selectable input (microphone), as the Settings dialog lists it.
struct AudioInputDevice
{
    QString id;                 // stable, persistable identifier (setInputDevice())
    QString name;               // human-readable description for the dropdown
    bool    isDefault = false;  // true for the current system default input
};

// ─────────────────────────────────────────────────────────────────────────────
//  PcmSource — a stream of pipeline-format PCM (pcmformat.h) that can be
//  started and stopped: what DictationController needs from the microphone,
//  and what AppController passes on to the window (the input level and the
//  inputs to choose from).
//
//  Threading: everything runs on the owner's thread but bufferReady(), which
//  may come on a thread of the source's own (see there).
//
//  AudioCapture is the real one.  Tests use a fake that emits buffers, levels
//  and errors on demand, so the app can be tested without a device.
// ─────────────────────────────────────────────────────────────────────────────
class PcmSource : public QObject
{
    Q_OBJECT
public:
    explicit PcmSource(QObject* parent = nullptr) : QObject(parent) {}
    ~PcmSource() override = default;

    virtual bool isCapturing() const = 0;

    // The inputs present now (the system default is flagged).
    virtual QList<AudioInputDevice> inputDevices() const = 0;

    // Capture from the input with this persisted id ("" = the system default).
    // While capturing, capture moves to it at once; otherwise the next start()
    // uses it.
    virtual void setInputDevice(const QString& id) = 0;

public slots:
    // Open the input.  On failure captureError() is emitted (before start()
    // returns) and isCapturing() stays false.  Idempotent.
    virtual void start() = 0;
    // Close the input.  No bufferReady() comes once this returns.  Idempotent.
    virtual void stop() = 0;

signals:
    // Each buffer of audio in the pipeline format, in order, one at a time.
    // Emitted on whatever thread read it, so that a Qt::DirectConnection to a
    // receiver that takes calls from any thread does not wait for the owner's.
    // The first may come before start() returns.
    void bufferReady(const QByteArray& pcm);
    // The input level in [0, 1] (RMS of each buffer), for a live meter.  0 when
    // capture ends, and none after that.
    void levelChanged(qreal level);
    // Capture could not start, or ended by itself (the input was unplugged):
    // isCapturing() is false.  `message` is human-readable for the UI.
    void captureError(const QString& message);
};
