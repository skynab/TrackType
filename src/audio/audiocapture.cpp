#include "audiocapture.h"

#include "logging.h"

#include <QAudioSource>
#include <QDebug>
#include <QIODevice>
#include <QMediaDevices>

AudioCapture::AudioCapture(QObject* parent)
    : PcmSource(parent)
{
}

AudioCapture::~AudioCapture()
{
    teardown();
}

void AudioCapture::setInputDevice(const QString& id)
{
    if (id == m_requestedId)
        return;
    m_requestedId = id;
    // Apply immediately when live so the meter/STT follow the new mic without a
    // manual restart; otherwise the id is picked up at the next start().
    if (isCapturing()) {
        stop();
        start();
    }
}

QList<AudioInputDevice> AudioCapture::inputDevices() const
{
    QList<AudioInputDevice> list;
    const QAudioDevice def = QMediaDevices::defaultAudioInput();
    const auto inputs = QMediaDevices::audioInputs();
    list.reserve(inputs.size());
    for (const QAudioDevice& d : inputs) {
        AudioInputDevice e;
        e.id        = QString::fromLatin1(d.id().toHex());
        e.name      = d.description();
        e.isDefault = (d.id() == def.id());
        list.append(e);
    }
    return list;
}

bool AudioCapture::isCapturing() const
{
    return m_source != nullptr;
}

// Returns false if the device's format cannot be converted for STT.
bool AudioCapture::resolveFormatAndDevice()
{
    const QAudioDevice def = QMediaDevices::defaultAudioInput();
    m_device = def;
    if (!m_requestedId.isEmpty()) {
        const QByteArray want = QByteArray::fromHex(m_requestedId.toLatin1());
        for (const QAudioDevice& d : QMediaDevices::audioInputs()) {
            if (d.id() == want) { m_device = d; break; }
        }
    }

    m_format = QAudioFormat();
    m_format.setSampleRate(PcmFormat::kSampleRate);
    m_format.setChannelCount(PcmFormat::kChannelCount);
    m_format.setSampleFormat(QAudioFormat::Int16);

    // Most backends convert to the requested format themselves (WASAPI,
    // PulseAudio, Core Audio).  If this device will not deliver the STT format,
    // capture in its preferred format and convert here, so the recognizer never
    // misreads e.g. 48 kHz stereo float as 16 kHz mono 16-bit.
    if (!m_device.isNull() && !m_device.isFormatSupported(m_format)) {
        const QAudioFormat pref = m_device.preferredFormat();
        qCInfo(lcAudio, "'%s' does not support 16 kHz mono Int16; "
                 "capturing its preferred format (%d Hz, %d ch, sample format %d) "
                 "and converting.",
                 qPrintable(m_device.description()),
                 pref.sampleRate(), pref.channelCount(), int(pref.sampleFormat()));
        m_format = pref;
    }

    PcmConverter::SampleFormat sf;
    switch (m_format.sampleFormat()) {
    case QAudioFormat::UInt8: sf = PcmConverter::SampleFormat::UInt8; break;
    case QAudioFormat::Int16: sf = PcmConverter::SampleFormat::Int16; break;
    case QAudioFormat::Int32: sf = PcmConverter::SampleFormat::Int32; break;
    case QAudioFormat::Float: sf = PcmConverter::SampleFormat::Float; break;
    default:
        qCWarning(lcAudio, "unsupported sample format %d",
                 int(m_format.sampleFormat()));
        return false;
    }
    if (m_format.sampleRate() <= 0 || m_format.channelCount() <= 0) {
        qCWarning(lcAudio, "device reported an invalid format (%d Hz, %d ch)",
                 m_format.sampleRate(), m_format.channelCount());
        return false;
    }
    m_converter.configure(m_format.sampleRate(), m_format.channelCount(), sf);
    return true;
}

void AudioCapture::start()
{
    if (m_source)
        return;   // already capturing — start() is idempotent

    const bool convertible = resolveFormatAndDevice();
    if (m_device.isNull()) {
        qCWarning(lcAudio, "no audio input device available");
        emit captureError(tr("No microphone found."));
        return;
    }
    if (!convertible) {
        emit captureError(tr("Could not open the selected microphone."));
        return;
    }

    m_source = new QAudioSource(m_device, m_format, this);
    // Room for kBufferMs of audio while the UI thread is busy (Qt's default
    // holds 250 ms, and what does not fit is dropped).  It only sets how much
    // can wait: audio is still delivered as soon as the device has it.
    m_source->setBufferSize(m_format.bytesForDuration(qint64(kBufferMs) * 1000));
    m_io = m_source->start();   // pull mode: read from the returned QIODevice
    if (!m_io) {
        qCWarning(lcAudio, "failed to start capture (state %d)",
                 int(m_source->state()));
        teardown();
        emit captureError(tr("Could not open the selected microphone."));
        return;
    }
    connect(m_io, &QIODevice::readyRead, this, [this]{ onReadyRead(); });
    m_reportedFullBuffer = false;
    qCDebug(lcAudio, "capturing from '%s' (%d Hz, %d ch, sample format %d; "
            "buffer %lld bytes = %lld ms)",
            qPrintable(m_device.description()), m_format.sampleRate(),
            m_format.channelCount(), int(m_format.sampleFormat()),
            qlonglong(m_source->bufferSize()),
            qlonglong(m_format.durationForBytes(int(m_source->bufferSize())) / 1000));
    emit captureStarted();
}

void AudioCapture::stop()
{
    if (!m_source)
        return;
    teardown();
    emit captureStopped();
}

void AudioCapture::teardown()
{
    if (m_io) {
        m_io->disconnect(this);
        m_io = nullptr;          // owned by m_source; do not delete separately
    }
    if (m_source) {
        m_source->stop();
        m_source->disconnect(this);
        // Delete synchronously (not deleteLater): QAudioSource's destructor tears
        // down the backend stream and its audio thread here and now, so rapid
        // start/stop toggling can never accumulate live sources or threads.
        delete m_source;
        m_source = nullptr;
    }
    m_converter.reset();
}

void AudioCapture::onReadyRead()
{
    if (!m_io)
        return;
    const QByteArray pcm = m_io->readAll();
    // Capture is read here, on the UI thread.  A read that finds the device
    // buffer full means the thread was busy (typing a long text, say) for as
    // long as the buffer holds, and the device may have dropped what came
    // next.  Said once per session: the log is where to look if words go
    // missing.
    const qsizetype capacity = m_source ? m_source->bufferSize() : 0;
    if (capacity > 0 && pcm.size() >= capacity && !m_reportedFullBuffer) {
        m_reportedFullBuffer = true;
        qCWarning(lcAudio, "capture buffer was full (%lld ms of audio): the UI thread "
                  "was busy too long and audio may have been lost",
                  qlonglong(m_format.durationForBytes(int(capacity)) / 1000));
    }
    if (!pcm.isEmpty())
        processPcm(pcm);
}

void AudioCapture::processPcm(const QByteArray& raw)
{
    // Everything downstream (STT, level meter) gets the pipeline format.
    const QByteArray pcm = m_converter.convert(raw);
    if (pcm.isEmpty())
        return;   // e.g. only part of a frame, or filling the resampler

    emit bufferReady(pcm);
    emit levelChanged(PcmFormat::rms(pcm));
}
