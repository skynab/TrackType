// Records the clips of the dictation eval (tests/eval/README.md): shows each
// prompt, records it through AudioCapture, as the app would hear it, and writes
// name.wav and name.txt.  Clips that are there already are left alone, so a set
// can be recorded in several sittings.
//
//     tracktype_record_clips <prompts.txt> <folder>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QTextStream>
#include <QtEndian>

#include "audiocapture.h"
#include "evalprompts.h"
#include "pcmformat.h"
#include "testwav.h"

namespace {

constexpr double kQuietPeak = 0.02;   // speech this low was hardly picked up
constexpr double kClipping  = 0.99;

// The loudest sample, from 0 to 1.
double peak(const QByteArray& pcm)
{
    int loudest = 0;
    for (qsizetype i = 0; i + 1 < pcm.size(); i += 2)
        loudest = qMax(loudest, qAbs(int(qFromLittleEndian<qint16>(pcm.constData() + i))));
    return loudest / 32768.0;
}

bool writeReference(const QString& path, const QString& text)
{
    QFile f(path);
    const QByteArray bytes = text.toUtf8();
    return f.open(QIODevice::WriteOnly | QIODevice::NewOnly)
        && f.write(bytes) == bytes.size() && f.flush();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream in(stdin);
    QTextStream out(stdout);

    const QStringList args = app.arguments();
    if (args.size() != 3) {
        out << "Usage: tracktype_record_clips <prompts.txt> <folder>\n";
        return 2;
    }
    QFile file(args.at(1));
    if (!file.open(QIODevice::ReadOnly)) {
        out << "Cannot read " << args.at(1) << ": " << file.errorString() << "\n";
        return 1;
    }
    QStringList problems;
    const QList<EvalPrompt> prompts =
        EvalPrompt::parse(QString::fromUtf8(file.readAll()), &problems);
    for (const QString& line : problems)
        out << "Not a prompt: " << line << "\n";
    if (!problems.isEmpty() || prompts.isEmpty())
        return 1;
    const QDir dir(args.at(2));
    if (!dir.mkpath(QStringLiteral("."))) {
        out << "Cannot create " << dir.path() << "\n";
        return 1;
    }

    AudioCapture mic;
    QMutex mutex;
    QByteArray pcm;   // under `mutex`: buffers come on the capture thread
    QObject::connect(&mic, &PcmSource::bufferReady, &mic, [&](const QByteArray& buffer) {
        QMutexLocker lock(&mutex);
        pcm += buffer;
    }, Qt::DirectConnection);
    QString error;
    QObject::connect(&mic, &PcmSource::captureError, &mic,
                     [&](const QString& message) { error = message; });

    // The answer typed, or "q" once there is no more input.
    auto ask = [&](const QString& question) {
        out << question << Qt::flush;
        const QString answer = in.readLine();
        return answer.isNull() ? QStringLiteral("q") : answer.trimmed().toLower();
    };

    int number = 0;
    for (const EvalPrompt& prompt : prompts) {
        ++number;
        const QString wav = dir.filePath(prompt.name + QStringLiteral(".wav"));
        const QString txt = dir.filePath(prompt.name + QStringLiteral(".txt"));
        if (QFile::exists(wav) || QFile::exists(txt)) {
            out << "[" << prompt.name << "] is there already\n";
            continue;
        }

        for (bool done = false; !done; ) {
            out << "\n[" << prompt.name << "]  " << number << " of " << prompts.size() << "\n\n    "
                << (prompt.say.isEmpty() ? QStringLiteral("Say nothing: ") + prompt.action
                                         : prompt.say)
                << "\n\n";
            QString answer = ask(QStringLiteral("Enter to start, s to skip, q to quit: "));
            if (answer == QLatin1String("q"))
                return 0;
            if (answer == QLatin1String("s"))
                break;

            {
                QMutexLocker lock(&mutex);
                pcm.clear();
            }
            mic.start();
            if (!mic.isCapturing()) {
                out << error << "\n";
                return 1;
            }
            ask(QStringLiteral("Recording. Enter to stop: "));
            mic.stop();   // no buffer comes after this
            QCoreApplication::processEvents();
            if (!error.isEmpty()) {
                out << error << "\n";
                return 1;
            }

            const double loudest = peak(pcm);
            out << QString::number(PcmFormat::msForBytes(pcm.size()) / 1000.0, 'f', 1)
                << " s, peak " << qRound(loudest * 100) << "%\n";
            if (loudest == 0.0)
                out << "Nothing but silence: may this terminal use the microphone?\n";
            else if (!prompt.say.isEmpty() && loudest < kQuietPeak)
                out << "Very quiet: is it the right microphone?\n";
            else if (loudest >= kClipping)
                out << "Too loud: the recording is clipped.\n";

            answer = ask(QStringLiteral("Enter to keep, r to record again, s to skip, q to quit: "));
            if (answer == QLatin1String("q"))
                return 0;
            if (answer == QLatin1String("r"))
                continue;
            if (answer != QLatin1String("s")
                && (!TestWav::write(wav, pcm) || !writeReference(txt, prompt.say))) {
                out << "Cannot write " << wav << " and its .txt\n";
                return 1;
            }
            done = true;
        }
    }
    out << "\nDone: the clips are in " << QDir::toNativeSeparators(dir.absolutePath()) << "\n";
    return 0;
}
