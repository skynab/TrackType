#include <QtTest>
#include <QThread>
#include <atomic>

#include "audiocapture.h"

// Tests for AudioCapture.
//
// Audio is hardware/environment dependent (CI runs headless with no microphone),
// so the start/stop test is written to be correct whether or not an input device
// is present: it asserts state consistency and crash-free teardown rather than
// that bytes actually flow.
class AudioCaptureTest : public QObject
{
    Q_OBJECT

private slots:
    void startStop_loopIsClean();
    void buffersDoNotWaitForTheOwnersThread();
    void lostDeviceEndsCaptureOnce();
};

void AudioCaptureTest::startStop_loopIsClean()
{
    AudioCapture cap;
    QVERIFY(!cap.isCapturing());

    // Rapid open/close cycles must never crash and must always end stopped.
    // With synchronous teardown this also guarantees no audio backend thread is
    // left running between cycles.
    for (int i = 0; i < 50; ++i) {
        cap.start();
        QTest::qWait(1);            // let the backend spin up / deliver buffers
        cap.stop();
        QVERIFY(!cap.isCapturing());
    }

    // start() is idempotent — calling it twice must not create a second source.
    cap.start();
    const bool capturing = cap.isCapturing();
    cap.start();
    QCOMPARE(cap.isCapturing(), capturing);

    cap.stop();
    QVERIFY(!cap.isCapturing());
    cap.stop();                     // stopping when already stopped is a no-op
    QVERIFY(!cap.isCapturing());
}

// Buffers come on the capture thread, while the thread that owns the
// AudioCapture is stuck; levels wait for that one.  Once stop() returns,
// neither comes, even for audio read just before.  Needs a microphone that
// delivers audio.
void AudioCaptureTest::buffersDoNotWaitForTheOwnersThread()
{
    AudioCapture cap;
    std::atomic<QThread*> bufferThread{nullptr};
    std::atomic<int>      buffers{0};
    connect(&cap, &PcmSource::bufferReady, this, [&](const QByteArray&){
        bufferThread = QThread::currentThread();
        ++buffers;
    }, Qt::DirectConnection);
    QThread* levelThread = nullptr;
    int levels = 0;
    qreal lastLevel = -1;
    connect(&cap, &PcmSource::levelChanged, this, [&](qreal level){
        lastLevel = level;
        levelThread = QThread::currentThread();
        ++levels;
    }, Qt::DirectConnection);

    cap.start();
    if (!cap.isCapturing())
        QSKIP("no microphone");
    if (!QTest::qWaitFor([&]{ return levels > 0; }, 2000)) {
        cap.stop();
        QSKIP("the microphone delivered no audio");
    }
    QCOMPARE(levelThread, QThread::currentThread());
    QVERIFY(bufferThread.load() && bufferThread.load() != QThread::currentThread());

    // This thread stuck, no events handled: audio still flows, levels wait.
    const int buffersBefore = buffers, levelsBefore = levels;
    QTest::qSleep(500);
    QVERIFY(buffers > buffersBefore);
    QCOMPARE(levels, levelsBefore);

    cap.stop();
    const int atStop = buffers;
    QTest::qWait(200);   // anything already queued is delivered now, or never
    QCOMPARE(buffers.load(), atStop);
    QCOMPARE(levels, levelsBefore + 1);   // only stop()'s own: silence
    QCOMPARE(lastLevel, 0.0);
}

// A device cannot be unplugged here, so the loss is reported by hand.
void AudioCaptureTest::lostDeviceEndsCaptureOnce()
{
    AudioCapture cap;
    QSignalSpy errors(&cap, &PcmSource::captureError);
    QVERIFY(QMetaObject::invokeMethod(&cap, "onDeviceLost"));
    QCOMPARE(errors.count(), 0);   // not capturing: nothing was lost

    cap.start();
    if (!cap.isCapturing())
        QSKIP("no microphone");
    QVERIFY(QMetaObject::invokeMethod(&cap, "onDeviceLost"));
    QVERIFY(!cap.isCapturing());
    QVERIFY(QMetaObject::invokeMethod(&cap, "onDeviceLost"));   // both ways of telling
    QCOMPARE(errors.count(), 1);

    cap.start();   // and it can start again
    QVERIFY(cap.isCapturing());
    QCOMPARE(errors.count(), 1);
}

QTEST_MAIN(AudioCaptureTest)
#include "tst_audiocapture.moc"
