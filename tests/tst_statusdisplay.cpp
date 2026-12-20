#include <QtTest>

#include "statusdisplay.h"
#include "theme.h"

// Colours are compared as text (Theme's are C strings).
static QString colour(const char* c) { return QString::fromLatin1(c); }

// How AppController's status shows: the dot's colour and the text.
class StatusDisplayTest : public QObject
{
    Q_OBJECT

private slots:
    void everyStatusHasText();
    void coloursByKind();
    void errorShowsInstead();
};

void StatusDisplayTest::everyStatusHasText()
{
    const QMetaEnum statuses = QMetaEnum::fromType<AppController::Status>();
    QSet<QString> texts;
    for (int i = 0; i < statuses.keyCount(); ++i) {
        const auto status = AppController::Status(statuses.value(i));
        const QString text = StatusDisplay::of(status).text;
        QVERIFY2(!text.isEmpty(), statuses.key(i));
        texts.insert(text);
    }
    QCOMPARE(texts.size(), statuses.keyCount());   // no two read the same
}

void StatusDisplayTest::coloursByKind()
{
    using Status = AppController::Status;
    QCOMPARE(colour(StatusDisplay::of(Status::NoModel).color), colour(Theme::Danger));
    QCOMPARE(colour(StatusDisplay::of(Status::Downloading).color), colour(Theme::Accent));   // busy
    QCOMPARE(colour(StatusDisplay::of(Status::Ready).color), colour(Theme::StatusIdle));
    QCOMPARE(colour(StatusDisplay::of(Status::Listening).color), colour(Theme::StatusListening));
    QCOMPARE(colour(StatusDisplay::of(Status::Paused).color), colour(Theme::StatusPaused));
}

void StatusDisplayTest::errorShowsInstead()
{
    const StatusDisplay shown = StatusDisplay::of(AppController::Status::Ready,
                                                  QStringLiteral("No microphone found."));
    QCOMPARE(colour(shown.color), colour(Theme::Danger));
    QCOMPARE(shown.text, QStringLiteral("No microphone found."));
}

QTEST_GUILESS_MAIN(StatusDisplayTest)
#include "tst_statusdisplay.moc"
