cmake_minimum_required(VERSION 3.16)

# Qt 6, as for the app (see the top-level CMakeLists.txt).
find_package(Qt6 REQUIRED COMPONENTS Core Test Multimedia)

add_executable(tst_placeholder
    tst_placeholder.cpp
)

target_include_directories(tst_placeholder PRIVATE ${CMAKE_SOURCE_DIR})

target_link_libraries(tst_placeholder PRIVATE
    Qt6::Core
    Qt6::Test
)

add_test(NAME Placeholder COMMAND tst_placeholder)

# AudioCapture: exercises the PcmChunker accumulator and start/stop teardown.
# Compiles audiocapture.cpp directly (no separate library target exists).
add_executable(tst_audiocapture
    tst_audiocapture.cpp
    ${CMAKE_SOURCE_DIR}/audiocapture.cpp
    ${CMAKE_SOURCE_DIR}/pcmconverter.cpp
)

target_include_directories(tst_audiocapture PRIVATE ${CMAKE_SOURCE_DIR})

target_link_libraries(tst_audiocapture PRIVATE
    Qt6::Core
    Qt6::Test
    Qt6::Multimedia
)

add_test(NAME AudioCapture COMMAND tst_audiocapture)

# TextNormalizer — pure spacing/capitalization logic (no window, no injection).
add_executable(tst_textnormalizer
    tst_textnormalizer.cpp
    ${CMAKE_SOURCE_DIR}/textnormalizer.cpp
)
target_include_directories(tst_textnormalizer PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_textnormalizer PRIVATE Qt6::Core Qt6::Test)
add_test(NAME TextNormalizer COMMAND tst_textnormalizer)

# TranscriptProcessor — command map + dictation passthrough (headless, fast).
add_executable(tst_transcriptprocessor
    tst_transcriptprocessor.cpp
    ${CMAKE_SOURCE_DIR}/transcriptprocessor.cpp
    ${CMAKE_SOURCE_DIR}/textnormalizer.cpp
)
target_include_directories(tst_transcriptprocessor PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_transcriptprocessor PRIVATE Qt6::Core Qt6::Test)
add_test(NAME TranscriptProcessor COMMAND tst_transcriptprocessor)

# PcmConverter — device format → 16 kHz mono 16-bit (headless, fast).
add_executable(tst_pcmconverter
    tst_pcmconverter.cpp
    ${CMAKE_SOURCE_DIR}/pcmconverter.cpp
)
target_include_directories(tst_pcmconverter PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_pcmconverter PRIVATE Qt6::Core Qt6::Test)
add_test(NAME PcmConverter COMMAND tst_pcmconverter)

# SpeechDetector — framing + adaptive speech/silence decisions (headless, fast).
add_executable(tst_speechdetector
    tst_speechdetector.cpp
    ${CMAKE_SOURCE_DIR}/speechdetector.cpp
)
target_include_directories(tst_speechdetector PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_speechdetector PRIVATE Qt6::Core Qt6::Test)
add_test(NAME SpeechDetector COMMAND tst_speechdetector)

# NonSpeechFilter — removes whisper's captions for non-speech sounds (headless, fast).
add_executable(tst_nonspeechfilter
    tst_nonspeechfilter.cpp
    ${CMAKE_SOURCE_DIR}/nonspeechfilter.cpp
)
target_include_directories(tst_nonspeechfilter PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_nonspeechfilter PRIVATE Qt6::Core Qt6::Test)
add_test(NAME NonSpeechFilter COMMAND tst_nonspeechfilter)

# LanguagePolicy — per-session language lock for auto-detect (headless, fast).
add_executable(tst_languagepolicy
    tst_languagepolicy.cpp
    ${CMAKE_SOURCE_DIR}/languagepolicy.cpp
)
target_include_directories(tst_languagepolicy PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_languagepolicy PRIVATE Qt6::Core Qt6::Test)
add_test(NAME LanguagePolicy COMMAND tst_languagepolicy)

# AppSettings — QSettings keys, defaults and round trip (headless, fast).
add_executable(tst_appsettings
    tst_appsettings.cpp
    ${CMAKE_SOURCE_DIR}/appsettings.cpp
    ${CMAKE_SOURCE_DIR}/modelmanager.cpp
    ${CMAKE_SOURCE_DIR}/transcriptprocessor.cpp
    ${CMAKE_SOURCE_DIR}/textnormalizer.cpp
)
target_include_directories(tst_appsettings PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_appsettings PRIVATE Qt6::Core Qt6::Test)
add_test(NAME AppSettings COMMAND tst_appsettings)

# WER scorer used by the dictation eval (headless, fast).
add_executable(tst_wer
    tst_wer.cpp
    wer.cpp
)
target_include_directories(tst_wer PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_wer PRIVATE Qt6::Core Qt6::Test)
add_test(NAME Wer COMMAND tst_wer)

# Whisper end-to-end integration test.  Links the vendored whisper static lib and
# compiles the engine directly.  Runs only when TRACKTYPE_TEST_MODEL points at a
# real model (otherwise it skips), so the binary always builds but inference runs
# only where a model is provided (Linux CI).
add_executable(tst_whisperengine
    tst_whisperengine.cpp
    ${CMAKE_SOURCE_DIR}/whisperengine.cpp
    ${CMAKE_SOURCE_DIR}/speechdetector.cpp
    ${CMAKE_SOURCE_DIR}/nonspeechfilter.cpp
    ${CMAKE_SOURCE_DIR}/languagepolicy.cpp
    ${CMAKE_SOURCE_DIR}/transcriptprocessor.cpp
    ${CMAKE_SOURCE_DIR}/textnormalizer.cpp
    # SttEngine has Q_OBJECT but no .cpp; list the header so AUTOMOC generates its
    # moc (it provides the base-class metaobject/signals WhisperSttEngine needs).
    ${CMAKE_SOURCE_DIR}/sttengine.h
)

target_include_directories(tst_whisperengine PRIVATE ${CMAKE_SOURCE_DIR})

target_compile_definitions(tst_whisperengine PRIVATE
    TT_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

target_link_libraries(tst_whisperengine PRIVATE
    Qt6::Core
    Qt6::Test
    Qt6::Multimedia
    whisper
)

add_test(NAME Whisper COMMAND tst_whisperengine)

# Dictation accuracy eval: word error rate of a model over a folder of recorded
# clips, fed through the engine's live VAD/segmentation path.  Skips unless
# TRACKTYPE_TEST_MODEL and TRACKTYPE_EVAL_DIR are set — see tests/eval/README.md.
add_executable(tst_dictationeval
    tst_dictationeval.cpp
    wer.cpp
    ${CMAKE_SOURCE_DIR}/pcmconverter.cpp
    ${CMAKE_SOURCE_DIR}/whisperengine.cpp
    ${CMAKE_SOURCE_DIR}/speechdetector.cpp
    ${CMAKE_SOURCE_DIR}/nonspeechfilter.cpp
    ${CMAKE_SOURCE_DIR}/languagepolicy.cpp
    ${CMAKE_SOURCE_DIR}/sttengine.h
)
target_include_directories(tst_dictationeval PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(tst_dictationeval PRIVATE
    Qt6::Core
    Qt6::Test
    Qt6::Multimedia
    whisper
)
add_test(NAME DictationEval COMMAND tst_dictationeval)
set_tests_properties(DictationEval PROPERTIES TIMEOUT 14400)
