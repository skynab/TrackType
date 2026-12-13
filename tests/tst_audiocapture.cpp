#include <QtTest>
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

QTEST_MAIN(AudioCaptureTest)
#include "tst_audiocapture.moc"
