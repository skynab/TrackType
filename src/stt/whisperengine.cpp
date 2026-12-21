#include "whisperengine.h"

#include "whisperdecoder.h"

WhisperSttEngine::WhisperSttEngine(QObject* parent)
    : ThreadedSttEngine([](const QString& path) -> std::unique_ptr<SpeechDecoder> {
          return WhisperDecoder::load(path);
      }, parent)
{
}
