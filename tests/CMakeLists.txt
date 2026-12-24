cmake_minimum_required(VERSION 3.16)

# Qt 6, as for the app (see the top-level CMakeLists.txt).
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Test)

# The tests' own texts are not for the translation files (update_translations,
# see the top-level CMakeLists.txt).
set_property(DIRECTORY PROPERTY QT_EXCLUDE_FROM_TRANSLATION ON)

# Every test that does not link whisper, so CI (and anyone) can build them all
# without compiling whisper.cpp:  cmake --build <dir> --target tracktype_fast_tests
add_custom_target(tracktype_fast_tests)

# One QtTest executable, named after its source file, registered with ctest.
# The code under test comes from the libraries the top-level CMakeLists.txt
# defines (tracktype_core, tracktype_audio, tracktype_stt, ...), sources under src/.
function(tracktype_add_test test_name source)
    get_filename_component(target ${source} NAME_WE)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE Qt6::Test ${ARGN})
    add_test(NAME ${test_name} COMMAND ${target})
endfunction()

# tracktype_test(<ctest name> <source> [libraries...]): a fast test, part of
# tracktype_fast_tests.
function(tracktype_test test_name source)
    tracktype_add_test(${test_name} ${source} ${ARGN})
    get_filename_component(target ${source} NAME_WE)
    add_dependencies(tracktype_fast_tests ${target})
endfunction()

# tracktype_whisper_test(<ctest name> <source> [libraries...]): a test that
# links whisper (tracktype_stt), left out of tracktype_fast_tests.
function(tracktype_whisper_test test_name source)
    tracktype_add_test(${test_name} ${source} ${ARGN})
endfunction()

# ── Fast, headless tests (Qt Core only; no whisper) ───────────────────────────
tracktype_test(DictationController tst_dictationcontroller.cpp tracktype_core)  # the session: typing, retracting, undo, pause
tracktype_test(GpuChoice           tst_gpuchoice.cpp           tracktype_core)  # which GPU decodes, and whether it can run Large
tracktype_test(Keystrokes          tst_keystrokes.cpp          tracktype_core)  # Backspace counts and key-event chunks by grapheme
tracktype_test(LanguagePolicy      tst_languagepolicy.cpp      tracktype_core)  # per-session language lock for auto-detect
tracktype_test(Languages           tst_languages.cpp           tracktype_core)  # language tables; UI list = translation files
tracktype_test(NonSpeechFilter     tst_nonspeechfilter.cpp     tracktype_core)  # drops whisper's captions for non-speech sounds
tracktype_test(PcmConverter        tst_pcmconverter.cpp        tracktype_core)  # device format → 16 kHz mono 16-bit
tracktype_test(RecognitionSession  tst_recognitionsession.cpp  tracktype_core)  # what is decoded, how: beam, language, prompt, pacing
tracktype_test(SpeechDetector      tst_speechdetector.cpp      tracktype_core)  # framing + adaptive speech/silence decisions
tracktype_test(TextNormalizer      tst_textnormalizer.cpp      tracktype_core)  # spacing/capitalization
tracktype_test(ThreadedSttEngine   tst_threadedsttengine.cpp   tracktype_core)  # recognizer thread: loads, backlog, stopping
tracktype_test(TranscriptProcessor tst_transcriptprocessor.cpp tracktype_core)  # command map + dictation passthrough
tracktype_test(TypedText           tst_typedtext.cpp           tracktype_core)  # live partial and committed text: replace, commit, undo
tracktype_test(UtteranceSegmenter  tst_utterancesegmenter.cpp  tracktype_core)  # utterances, lead-in, partial pacing, length cap
# Theme: the style sheets' colour tokens, and the sheets themselves, embedded
# with the rest of the app's resources.
tracktype_test(Theme tst_theme.cpp tracktype_theme)
target_sources(tst_theme PRIVATE ../resources.qrc)
# Languages checks its UI list against the translation files themselves.
target_compile_definitions(tst_languages PRIVATE
    TT_TRANSLATIONS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../translations")

# Every text in the source, as lupdate finds it, is translated in every file.
tracktype_test(Translations tst_translations.cpp)
target_compile_definitions(tst_translations PRIVATE
    TT_LUPDATE="$<TARGET_FILE:Qt6::lupdate>"
    TT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../src"
    TT_TRANSLATIONS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../translations")

# The preferences: QSettings keys, defaults, round trip, the rules that tie
# them together.
tracktype_test(AppSettings tst_appsettings.cpp tracktype_settings)

# WER scorer used by the dictation eval.
tracktype_test(Wer tst_wer.cpp)
target_sources(tst_wer PRIVATE wer.cpp)

# The eval's clips: the prompts to record, and the WAV files written.
tracktype_test(EvalClips tst_evalclips.cpp tracktype_core)
target_compile_definitions(tst_evalclips PRIVATE
    TT_EVAL_PROMPTS="${CMAKE_CURRENT_SOURCE_DIR}/eval/prompts.txt")

# Records them: a tool to run by hand, built with the fast tests so that it
# keeps building.  See tests/eval/README.md.
add_executable(tracktype_record_clips recordclips.cpp)
target_link_libraries(tracktype_record_clips PRIVATE tracktype_audio)
add_dependencies(tracktype_fast_tests tracktype_record_clips)

# The models offered: the catalog's and the whisper models the user added to
# the models folder, told from other files by their header.
tracktype_test(ModelCatalog tst_modelcatalog.cpp tracktype_models)

# Model files: found on disk, or downloaded (from file:// URLs here), verified,
# and a superseded download dropped.
tracktype_test(ModelProvisioner tst_modelprovisioner.cpp tracktype_models)

# One download: the file it replaces is kept unless a verified copy arrives,
# and a server that stops sending fails it (a local server that goes quiet).
tracktype_test(ModelDownloader tst_modeldownloader.cpp tracktype_models Qt6::Network)

# The app without its windows: settings reach the pipeline only when they
# change, the model is provisioned and loaded, hotkey toggle / push-to-talk,
# the start/stop cue, one status from the model's download to the session.
tracktype_test(AppController tst_appcontroller.cpp tracktype_app)

# The texts dictated lately: kept only while enabled, in a file only the user
# can read, the oldest dropped.
tracktype_test(TranscriptHistory tst_transcripthistory.cpp tracktype_app)

# A newer release told from GitHub's answer, and the check itself, against a
# local server.
tracktype_test(UpdateChecker tst_updatechecker.cpp tracktype_update Qt6::Network)

# The first-run setup, applied as it is made, and the history's window.
tracktype_test(SetupDialog tst_setupdialog.cpp tracktype_ui)
target_sources(tst_setupdialog PRIVATE ../resources.qrc)

# How the app's status shows: the status dot's colour and text, errors first.
tracktype_test(StatusDisplay tst_statusdisplay.cpp tracktype_app)

# The OS kept in step with the settings: the hotkey registered and a refusal
# reported, launch at login re-asserted, the UI language followed.
tracktype_test(SystemIntegration tst_systemintegration.cpp tracktype_app)

# Clipboard paste mode: the user's clipboard comes back, once, in full.
tracktype_test(ClipboardPaste tst_clipboardpaste.cpp tracktype_inject)

# TextInjector: which mode types how, and which keys reach the OS (a recorder
# stands in for the OS's KeyboardOutput).
tracktype_test(TextInjector tst_textinjector.cpp tracktype_inject)

# Typing through X11: which keys type a text as they are, and which spares are
# remapped, in how few round trips (no X server needed).
tracktype_test(X11Typing tst_x11typing.cpp tracktype_inject)

# The voice-commands editor: outputs shown escaped and read back unchanged,
# phrases normalized, empty rows dropped.
tracktype_test(CommandsEditor tst_commandseditor.cpp tracktype_ui)

# The Settings dialog: every setting shown and read back unchanged, Reset and
# Cancel, the controls AppSettings' rules disable, no control without text.
tracktype_test(SettingsDialog tst_settingsdialog.cpp tracktype_ui)
target_sources(tst_settingsdialog PRIVATE ../resources.qrc)   # the logo and toggle icons

# The toolbar over a real AppController with fakes: the status dot and the
# Dictate button follow the state, applied settings reach the window, where
# it was left, and the model's download and failure dialogs (ModelDialogs).
tracktype_test(MainWindow tst_mainwindow.cpp tracktype_ui)
target_sources(tst_mainwindow PRIVATE ../resources.qrc)   # icons and style sheets

# Docking the toolbar to a screen edge: where it is put and dragged, sliding
# away when the cursor leaves and back when it touches the sliver.
tracktype_test(EdgeDock tst_edgedock.cpp tracktype_ui)

# The UI language: one translator at a time, previews that end, English as
# no translator.
tracktype_test(UiLanguage tst_uilanguage.cpp tracktype_ui)

# The global hotkey on this OS: which keys map, and what is refused before the
# OS is asked (no real hotkey is registered).
tracktype_test(GlobalHotkey tst_globalhotkey.cpp tracktype_platform)

# The Wayland desktops' portals for the hotkey and typing, against a fake one.
# Needs a D-Bus session (dbus-run-session), else it skips.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    tracktype_test(Portal tst_portal.cpp tracktype_platform)
endif()

# Launching at login: which program the macOS and Linux entries start (an
# AppImage, not its mount), escaped as each format asks; written and removed.
tracktype_test(LoginEntry tst_loginentry.cpp tracktype_platform)

# AudioCapture: start/stop teardown, correct with or without a microphone.
tracktype_test(AudioCapture tst_audiocapture.cpp tracktype_audio)

# ── Tests that link whisper ───────────────────────────────────────────────────
# Whisper end-to-end integration test: WhisperSttEngine over a real model.
# Runs only when TRACKTYPE_TEST_MODEL points at one (otherwise it skips), so
# the binary always builds but inference runs only where a model is provided
# (Linux CI).  The engine's threading is tested without a model in
# tst_threadedsttengine.
tracktype_whisper_test(Whisper tst_whisperengine.cpp tracktype_stt)
target_compile_definitions(tst_whisperengine PRIVATE
    TT_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# Dictation accuracy eval: word error rate of a model over a folder of recorded
# clips, fed through the engine's live VAD/segmentation path.  Skips unless
# TRACKTYPE_TEST_MODEL and TRACKTYPE_EVAL_DIR are set — see tests/eval/README.md.
tracktype_whisper_test(DictationEval tst_dictationeval.cpp tracktype_stt)
target_sources(tst_dictationeval PRIVATE wer.cpp speechgate.cpp)
# The Silero model, for TRACKTYPE_EVAL_GATE.  Upstream names it for its tests,
# but unlike the other files named so there, it is the whole model.
target_compile_definitions(tst_dictationeval PRIVATE
    TT_VAD_MODEL="${whisper_SOURCE_DIR}/models/for-tests-silero-v6.2.0-ggml.bin")
set_tests_properties(DictationEval PROPERTIES TIMEOUT 14400)
