#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>

#include "pcmformat.h"

// Minimal RIFF/WAVE reader for test fixtures.  Reports the "fmt " chunk so a
// caller can reject audio that is not the STT capture format (mono / 16 kHz /
// signed 16-bit PCM) instead of feeding it to the recognizer as garbage.
struct TestWav
{
    QByteArray pcm;            // contents of the "data" chunk
    // 1 = integer PCM, 3 = IEEE float.  WAVE_FORMAT_EXTENSIBLE (0xFFFE) is
    // resolved to its sub-format, so callers only see the real encoding.
    int     formatTag     = 0;
    int     channels      = 0;
    int     sampleRate    = 0;
    int     bitsPerSample = 0;
    QString error;             // empty on success

    bool ok() const { return error.isEmpty(); }

    bool isSttFormat() const
    {
        return formatTag == 1 && channels == PcmFormat::kChannelCount
            && sampleRate == PcmFormat::kSampleRate
            && bitsPerSample == 8 * PcmFormat::kBytesPerSample;
    }

    QString describeFormat() const
    {
        return QStringLiteral("%1 Hz, %2 ch, %3-bit, format tag 0x%4")
            .arg(sampleRate).arg(channels).arg(bitsPerSample)
            .arg(formatTag, 0, 16);
    }

    // Duration of `pcm`, assuming the STT format.
    int durationMs() const { return int(PcmFormat::msForBytes(pcm.size())); }

    // Write `pcm`, in the STT capture format, as a WAV file.  False if the file
    // could not be written in full, or is there already.
    static bool write(const QString& path, const QByteArray& pcm)
    {
        QByteArray head;
        auto put = [&head](quint32 value, int bytes) {
            for (int i = 0; i < bytes; ++i)
                head += char(quint8(value >> (8 * i)));
        };
        const quint32 frame = PcmFormat::kChannelCount * PcmFormat::kBytesPerSample;
        head += "RIFF";
        put(quint32(36 + pcm.size()), 4);
        head += "WAVEfmt ";
        put(16, 4);
        put(1, 2);   // integer PCM
        put(PcmFormat::kChannelCount, 2);
        put(PcmFormat::kSampleRate, 4);
        put(PcmFormat::kSampleRate * frame, 4);
        put(frame, 2);
        put(8 * PcmFormat::kBytesPerSample, 2);
        head += "data";
        put(quint32(pcm.size()), 4);

        QFile f(path);
        return f.open(QIODevice::WriteOnly | QIODevice::NewOnly)
            && f.write(head) == head.size() && f.write(pcm) == pcm.size() && f.flush();
    }

    static TestWav read(const QString& path)
    {
        TestWav w;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            w.error = QStringLiteral("cannot open file");
            return w;
        }
        const QByteArray all = f.readAll();
        if (all.size() < 12 || all.left(4) != "RIFF" || all.mid(8, 4) != "WAVE") {
            w.error = QStringLiteral("not a RIFF/WAVE file");
            return w;
        }

        auto u16 = [&](int at) {
            return quint32(quint8(all[at])) | (quint32(quint8(all[at + 1])) << 8);
        };
        auto u32 = [&](int at) { return u16(at) | (u16(at + 2) << 16); };

        bool haveFmt = false, haveData = false;
        int pos = 12;
        while (pos + 8 <= all.size()) {
            const QByteArray id = all.mid(pos, 4);
            const quint32 sz = u32(pos + 4);
            pos += 8;
            if (id == "fmt " && sz >= 16 && pos + 16 <= all.size()) {
                w.formatTag     = int(u16(pos));
                w.channels      = int(u16(pos + 2));
                w.sampleRate    = int(u32(pos + 4));
                w.bitsPerSample = int(u16(pos + 14));
                if (w.formatTag == 0xFFFE && sz >= 26 && pos + 26 <= all.size())
                    w.formatTag = int(u16(pos + 24));   // first field of the sub-format GUID
                haveFmt = true;
            } else if (id == "data") {
                w.pcm = all.mid(pos, int(qMin<qint64>(sz, all.size() - pos)));
                haveData = true;
            }
            // Streamed recordings may leave the size at 0xFFFFFFFF; stop there.
            if (qint64(sz) >= qint64(all.size()) - pos)
                break;
            pos += int(sz) + (int(sz) & 1);   // chunks are word-aligned
        }
        if (!haveFmt)
            w.error = QStringLiteral("no fmt chunk");
        else if (!haveData)
            w.error = QStringLiteral("no data chunk");
        return w;
    }
};
