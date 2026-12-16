#include "keystrokes.h"

#include <QTextBoundaryFinder>

namespace {
// The grapheme-cluster boundaries of `text`, starting with 0 and ending with
// text.size().
QList<qsizetype> boundaries(const QString& text)
{
    QList<qsizetype> out;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    for (qsizetype pos = 0; pos >= 0; pos = finder.toNextBoundary())
        out << pos;
    return out;
}
} // namespace

int Keystrokes::count(const QString& text)
{
    if (text.isEmpty())
        return 0;
    return int(boundaries(text).size() - 1);
}

QStringList Keystrokes::chunks(const QString& text, int maxUnits)
{
    QStringList out;
    if (text.isEmpty())
        return out;
    if (maxUnits <= 0 || text.size() <= maxUnits)
        return {text};

    const QList<qsizetype> b = boundaries(text);
    qsizetype start = 0;
    for (qsizetype i = 1; i < b.size(); ++i) {
        // Cut before the cluster that ends at b[i] if it would overflow the
        // piece, unless the piece is still empty (an oversized cluster).
        if (b[i] - start > maxUnits && b[i - 1] > start) {
            out << text.mid(start, b[i - 1] - start);
            start = b[i - 1];
        }
    }
    out << text.mid(start);
    return out;
}
