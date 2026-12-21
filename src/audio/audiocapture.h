#pragma once

#include <QList>
#include <QString>

#include "pcmsource.h"

QT_BEGIN_NAMESPACE
class QThread;
QT_END_NAMESPACE

class CaptureWorker;   // defined in audiocapture.cpp

// ─────────────────────────────────────────────────────────────────────────────
//  AudioCapture — captures PCM in the pipeline's format (pcmformat.h: mono /
//  16 kHz / 16-bit little-endian) from a chosen input device and publishes it
//  via Qt signals: the contiguous stream (PcmSource::bufferReady), and a live
//  input level (PcmSource::levelChanged).  A device's id is the hex of its
//  QAudioDevice::id().
//
//  The device is read, and its audio converted, on a thread of its own, so
//  audio is never lost while the UI thread is busy (typing a long text, say):
//  it waits in the UI thread's queue instead, and the signals come on the
//  thread that owns the AudioCapture, in order.
//
//      device ─→ capture thread: read, convert, level ─queued─→ bufferReady()
//                                                                levelChanged()
//
//  start() and stop() finish their work on the capture thread before they
//  return, as PcmSource asks; a buffer already on its way when stop() was
//  called is dropped, so it never reaches a session that started after.
// ─────────────────────────────────────────────────────────────────────────────
class AudioCapture : public PcmSource
{
    Q_OBJECT
public:
    explicit AudioCapture(QObject* parent = nullptr);
    ~AudioCapture() override;

    QList<AudioInputDevice> inputDevices() const override;

    // Select the device by its persisted id.  An empty or unknown id falls back
    // to the system default.  If capture is running it is restarted on the new
    // device; otherwise the choice takes effect at the next start().
    void    setInputDevice(const QString& id) override;
    QString inputDeviceId() const { return m_requestedId; }

    bool isCapturing() const override { return m_capturing; }

public slots:
    // bufferReady(), levelChanged() and captureError() (no input device, or the
    // device/format could not be opened) come from PcmSource.
    void start() override;
    void stop() override;

private:
    QThread*       m_thread = nullptr;
    CaptureWorker* m_worker = nullptr;   // lives on m_thread
    QString        m_requestedId;        // persisted id ("" → system default)
    bool           m_capturing = false;
    int            m_session   = 0;      // tags the buffers of each start()
};
