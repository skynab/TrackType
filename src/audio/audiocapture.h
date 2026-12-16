#pragma once

#include <QtGlobal>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QByteArray>
#include <QList>
#include <QString>

#include "pcmconverter.h"
#include "pcmformat.h"
#include "pcmsource.h"

QT_BEGIN_NAMESPACE
class QAudioSource;
class QIODevice;
QT_END_NAMESPACE

// One selectable input (microphone) device, surfaced to the UI.
struct AudioInputDevice
{
    QString id;                 // stable, persistable identifier (hex of QAudioDevice::id())
    QString name;               // human-readable description for the dropdown
    bool    isDefault = false;  // true for the current system default input
};

// ─────────────────────────────────────────────────────────────────────────────
//  AudioCapture — captures PCM in the pipeline's format (pcmformat.h: mono /
//  16 kHz / 16-bit little-endian) from a chosen input device and publishes it
//  via Qt signals: the contiguous stream (PcmSource::bufferReady), and a live
//  input level.
// ─────────────────────────────────────────────────────────────────────────────
class AudioCapture : public PcmSource
{
    Q_OBJECT
public:
    explicit AudioCapture(QObject* parent = nullptr);
    ~AudioCapture() override;

    // Currently-available input devices (the system default is flagged).
    static QList<AudioInputDevice> availableDevices();

    // Select the device by its persisted id.  An empty or unknown id falls back
    // to the system default.  If capture is running it is restarted on the new
    // device; otherwise the choice takes effect at the next start().
    void    setInputDevice(const QString& id) override;
    QString inputDeviceId() const { return m_requestedId; }

    bool isCapturing() const override;

public slots:
    void start() override;
    void stop() override;

signals:
    // Normalised input level in [0,1] (RMS per buffer) for a live meter.
    void levelChanged(qreal level);
    // State-change notifications.
    void captureStarted();
    void captureStopped();
    // bufferReady() and captureError() (no input device, or the device/format
    // could not be opened) come from PcmSource.

private:
    void  teardown();
    void  onReadyRead();
    bool  resolveFormatAndDevice();
    void  processPcm(const QByteArray& raw);

    QString       m_requestedId;   // persisted id ("" → system default)
    QAudioFormat  m_format;      // what the device delivers
    PcmConverter  m_converter;   // m_format → STT format (pass-through if equal)
    QAudioDevice  m_device;
    QAudioSource* m_source = nullptr;
    QIODevice*    m_io     = nullptr;   // owned by m_source (pull-mode buffer)
};
