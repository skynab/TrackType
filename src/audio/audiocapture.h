#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include "pcmsource.h"

QT_BEGIN_NAMESPACE
class QMediaDevices;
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
//  The device is read, and its audio converted, on a thread of its own, and
//  bufferReady() is emitted there, so audio is neither lost nor late while the
//  UI thread is busy (typing a long text, say).  The level is for the UI and
//  comes on the thread that owns the AudioCapture.
//
//      device ─→ capture thread: read, convert ─┬─→ bufferReady()
//                                               └─ level ─queued─→ levelChanged()
//
//  start() and stop() finish their work on the capture thread before they
//  return, as PcmSource asks, so no buffer follows stop(); a level still on its
//  way then is dropped.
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
    // bufferReady() (on the capture thread), levelChanged() and captureError()
    // (no input device, the device/format could not be opened, or the device
    // was unplugged while capturing) come from PcmSource.
    void start() override;
    void stop() override;

private slots:
    // The device in use is gone, or stopped by itself: end the capture and say so.
    void onDeviceLost();

private:
    void onInputsChanged();

    QThread*       m_thread = nullptr;
    CaptureWorker* m_worker = nullptr;   // lives on m_thread
    QMediaDevices* m_devices = nullptr;  // says when a device comes or goes
    QString        m_requestedId;        // persisted id ("" → system default)
    bool           m_capturing = false;
    int            m_session   = 0;      // tags what the worker sends for each start()
    QByteArray     m_deviceId;           // the device being captured (QAudioDevice::id())
};
