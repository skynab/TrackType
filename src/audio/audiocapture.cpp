#include "audiocapture.h"

#include "logging.h"
#include "pcmconverter.h"
#include "pcmformat.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QIODevice>
#include <QMediaDevices>
#include <QThread>

#include <utility>

// ─────────────────────────────────────────────────────────────────────────────
//  CaptureWorker — lives on AudioCapture's thread: owns the QAudioSource and
//  the converter, reads the device as soon as it has audio, and sends out each
//  converted buffer, and its level (with the session's tag).
// ─────────────────────────────────────────────────────────────────────────────
class CaptureWorker : public QObject
{
    Q_OBJECT
public:
    enum class Opened { Ok, NoDevice, CannotOpen };

    ~CaptureWorker() override { close(); }

    // Open the device with persisted id `deviceId` ("" or unknown: the system
    // default); its levels carry `session`.
    Opened open(const QString& deviceId, int session);
    void   close();
    QByteArray deviceId() const { return m_device.id(); }

signals:
    // The device stopped without being told to (it was unplugged, say).
    void lost(int session);
    void captured(const QByteArray& pcm);
    void measured(qreal level, int session);

private:
    // How much audio can wait in the device to be read.  This thread does
    // nothing but read and convert, so it should never come close; the room
    // costs ~64 KB and keeps audio if the thread is ever held up.
    static constexpr int kBufferMs = 2000;

    bool resolveFormatAndDevice(const QString& deviceId);
    void onReadyRead();

    QAudioFormat  m_format;      // what the device delivers
    PcmConverter  m_converter;   // m_format → STT format (pass-through if equal)
    QAudioDevice  m_device;
    QAudioSource* m_source = nullptr;
    QIODevice*    m_io     = nullptr;   // owned by m_source (pull-mode buffer)
    int           m_session = 0;
    bool          m_reportedFullBuffer = false;   // this session's warning given
};

// Returns false if the device's format cannot be converted for STT.
bool CaptureWorker::resolveFormatAndDevice(const QString& deviceId)
{
    const QAudioDevice def = QMediaDevices::defaultAudioInput();
    m_device = def;
    if (!deviceId.isEmpty()) {
        const QByteArray want = QByteArray::fromHex(deviceId.toLatin1());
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

CaptureWorker::Opened CaptureWorker::open(const QString& deviceId, int session)
{
    close();
    m_session = session;

    const bool convertible = resolveFormatAndDevice(deviceId);
    if (m_device.isNull()) {
        qCWarning(lcAudio, "no audio input device available");
        return Opened::NoDevice;
    }
    if (!convertible)
        return Opened::CannotOpen;

    m_source = new QAudioSource(m_device, m_format, this);
    // Qt's default holds 250 ms, and what does not fit is dropped.  This only
    // sets how much can wait: audio is still delivered as soon as the device
    // has it.
    m_source->setBufferSize(m_format.bytesForDuration(qint64(kBufferMs) * 1000));
    m_io = m_source->start();   // pull mode: read from the returned QIODevice
    if (!m_io || m_source->state() == QAudio::StoppedState) {
        qCWarning(lcAudio, "failed to start capture (state %d)",
                 int(m_source->state()));
        close();
        return Opened::CannotOpen;
    }
    connect(m_io, &QIODevice::readyRead, this, &CaptureWorker::onReadyRead);
    // close() disconnects this first, so a stop seen here is not ours.
    connect(m_source, &QAudioSource::stateChanged, this, [this](QAudio::State state){
        if (state != QAudio::StoppedState)
            return;
        qCWarning(lcAudio, "'%s' stopped by itself (error %d)",
                  qPrintable(m_device.description()), int(m_source->error()));
        emit lost(m_session);
    });
    m_reportedFullBuffer = false;
    qCDebug(lcAudio, "capturing from '%s' (%d Hz, %d ch, sample format %d; "
            "buffer %lld bytes = %lld ms)",
            qPrintable(m_device.description()), m_format.sampleRate(),
            m_format.channelCount(), int(m_format.sampleFormat()),
            qlonglong(m_source->bufferSize()),
            qlonglong(m_format.durationForBytes(int(m_source->bufferSize())) / 1000));
    return Opened::Ok;
}

void CaptureWorker::close()
{
    if (m_io) {
        m_io->disconnect(this);
        m_io = nullptr;          // owned by m_source; do not delete separately
    }
    if (m_source) {
        m_source->disconnect(this);
        m_source->stop();
        // Delete synchronously (not deleteLater): QAudioSource's destructor tears
        // down the backend stream and its audio thread here and now, so rapid
        // start/stop toggling can never accumulate live sources or threads.
        delete m_source;
        m_source = nullptr;
    }
    m_converter.reset();
}

void CaptureWorker::onReadyRead()
{
    if (!m_io)
        return;
    const QByteArray raw = m_io->readAll();
    // A read that finds the device buffer full means this thread was held up
    // for as long as the buffer holds, and the device may have dropped what
    // came next.  Said once per session: the log is where to look if words go
    // missing.
    const qsizetype capacity = m_source ? m_source->bufferSize() : 0;
    if (capacity > 0 && raw.size() >= capacity && !m_reportedFullBuffer) {
        m_reportedFullBuffer = true;
        qCWarning(lcAudio, "capture buffer was full (%lld ms of audio): the capture "
                  "thread was held up and audio may have been lost",
                  qlonglong(m_format.durationForBytes(int(capacity)) / 1000));
    }
    if (raw.isEmpty())
        return;

    // Everything downstream (STT, level meter) gets the pipeline format.
    const QByteArray pcm = m_converter.convert(raw);
    if (pcm.isEmpty())
        return;   // e.g. only part of a frame, or filling the resampler
    emit captured(pcm);
    emit measured(PcmFormat::rms(pcm), m_session);
}

// ─────────────────────────────────────────────────────────────────────────────
//  AudioCapture
// ─────────────────────────────────────────────────────────────────────────────
namespace {
// Run `call` on the worker's thread and wait for it.
template <typename Call>
void onWorkerAndWait(CaptureWorker* worker, Call&& call)
{
    QMetaObject::invokeMethod(worker, std::forward<Call>(call), Qt::BlockingQueuedConnection);
}
} // namespace

AudioCapture::AudioCapture(QObject* parent)
    : PcmSource(parent)
    , m_thread(new QThread(this))
    , m_worker(new CaptureWorker)
{
    m_thread->setObjectName(QStringLiteral("AudioCapture"));
    m_worker->moveToThread(m_thread);
    // The worker is destroyed on its thread when the thread ends (closing the
    // device there, if still open).
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    // On the capture thread, as it is read.  stop() waits for that thread to
    // close the device, so none comes later.
    connect(m_worker, &CaptureWorker::captured, this, &PcmSource::bufferReady,
            Qt::DirectConnection);
    // On this one: it is only shown.
    connect(m_worker, &CaptureWorker::measured, this, [this](qreal level, int session){
        if (m_capturing && session == m_session)   // not from before stop()
            emit levelChanged(level);
    });

    // A device that goes away: some backends stop the source, others only drop
    // the device from the list.
    connect(m_worker, &CaptureWorker::lost, this, [this](int session){
        if (session == m_session)   // not one closed since
            onDeviceLost();
    });
    m_devices = new QMediaDevices(this);
    connect(m_devices, &QMediaDevices::audioInputsChanged, this, &AudioCapture::onInputsChanged);

    m_thread->start();
}

AudioCapture::~AudioCapture()
{
    stop();
    m_thread->quit();
    m_thread->wait();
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

void AudioCapture::start()
{
    if (m_capturing)
        return;   // already capturing — start() is idempotent

    const int     session  = ++m_session;
    const QString deviceId = m_requestedId;
    CaptureWorker::Opened opened = CaptureWorker::Opened::CannotOpen;
    onWorkerAndWait(m_worker, [&]{
        opened     = m_worker->open(deviceId, session);
        m_deviceId = m_worker->deviceId();   // this thread waits meanwhile
    });

    switch (opened) {
    case CaptureWorker::Opened::Ok:
        m_capturing = true;
        return;
    case CaptureWorker::Opened::NoDevice:
        emit captureError(tr("No microphone found."));
        return;
    case CaptureWorker::Opened::CannotOpen:
        emit captureError(tr("Could not open the selected microphone."));
        return;
    }
}

void AudioCapture::stop()
{
    if (!m_capturing)
        return;
    m_capturing = false;   // from here on, levels still on their way are dropped
    onWorkerAndWait(m_worker, [w = m_worker]{ w->close(); });
    emit levelChanged(0);
}

void AudioCapture::onInputsChanged()
{
    if (!m_capturing)
        return;
    for (const QAudioDevice& d : QMediaDevices::audioInputs()) {
        if (d.id() == m_deviceId)
            return;
    }
    qCWarning(lcAudio, "the microphone in use is no longer there");
    onDeviceLost();
}

void AudioCapture::onDeviceLost()
{
    if (!m_capturing)
        return;
    stop();
    emit captureError(tr("The microphone was disconnected."));
}

#include "audiocapture.moc"
