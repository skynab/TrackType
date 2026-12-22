#pragma once

#include <QByteArray>
#include <QtEndian>

// The start of a whisper model file in ggml format, which is all that
// ModelCatalog reads of one.  Not a model whisper could load.
namespace TestModel {

inline QByteArray withVocabulary(qint32 size)
{
    QByteArray head(8, '\0');
    qToLittleEndian<quint32>(0x67676d6c, head.data());   // "ggml"
    qToLittleEndian<qint32>(size, head.data() + 4);
    return head + "weights";
}

inline QByteArray english()      { return withVocabulary(51864); }
inline QByteArray multilingual() { return withVocabulary(51865); }

} // namespace TestModel
