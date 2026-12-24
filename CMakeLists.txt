cmake_minimum_required(VERSION 3.16)

# The oldest macOS the app runs on (other systems ignore this).  Unset, it would
# be the one it is built on.  Accelerate's BLAS interface, which whisper.cpp uses,
# needs 13.3, and Qt 6.11 needs 13.  It must come before project(); the bundle's
# Info.plist takes it from here.  Not a plain default: a build folder from before
# this has the variable, empty.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3 CACHE STRING "Oldest macOS to run on" FORCE)
endif()

project(TrackType VERSION 0.9.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ── Version ───────────────────────────────────────────────────────────────────
# The version is project(VERSION) above; BUILD_NUMBER is CI's run number
# (-DBUILD_NUMBER=<n>), 0 for a local build.  The code reads both from the
# generated version.h (tracktype_version), rewritten only when they change, so
# a new build number rebuilds only what includes it.  app.rc and the macOS
# bundle take them below, and <build>/VERSION carries the version to the
# Windows installer (installer/*.wxs take it as the WiX variable Version; see
# the CI workflow).
if(NOT DEFINED BUILD_NUMBER)
    set(BUILD_NUMBER 0)
endif()
configure_file(src/version.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/version.h" @ONLY)
add_library(tracktype_version INTERFACE)
target_include_directories(tracktype_version INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(WRITE "${CMAKE_BINARY_DIR}/VERSION" "${PROJECT_VERSION}\n")

# ── Qt ────────────────────────────────────────────────────────────────────────
# Qt 6 only: audio capture needs QAudioSource / QMediaDevices (Qt 6.2+).
# LinguistTools: lrelease compiles the UI translations (see Translations below).
find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Svg Multimedia Network LinguistTools)
message(STATUS "TrackType: building with Qt6 ${Qt6_VERSION}")

# ── whisper.cpp (fetched at configure time, pinned) ───────────────────────────
# The v1.9.1 release source, checked against its SHA-256; to update, change the
# URL and the hash together.  It is downloaded once per build folder.  To build
# offline, point CMake at an unpacked copy of the same release:
#   cmake -B build -DFETCHCONTENT_SOURCE_DIR_WHISPER=/path/to/whisper.cpp-1.9.1
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)   # extracted files get the extraction time
endif()
# EXCLUDE_FROM_ALL: only what the app links is built, and none of whisper.cpp
# is installed or packaged with it (its install rules want libraries that are
# not built here).  FetchContent takes it from CMake 3.28; see below for older.
set(TT_WHISPER_EXCLUDE "")
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
    set(TT_WHISPER_EXCLUDE EXCLUDE_FROM_ALL)
endif()
FetchContent_Declare(whisper
    ${TT_WHISPER_EXCLUDE}
    URL      https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v1.9.1.tar.gz
    URL_HASH SHA256=147267177eef7b22ec3d2476dd514d1b12e160e176230b740e3d1bd600118447
)

# Built as a static library — all GPU/accelerator backends and the upstream
# examples/tests are disabled before pulling the project in, except Apple's
# Accelerate framework on macOS and Metal on Apple silicon (below).  Linking the `whisper` target
# transitively provides ggml and the whisper.h include path.
#
# These are forced CACHE values (not plain variables) so they win regardless of
# the policy version (CMP0077) in effect inside the whisper.cpp project.
set(BUILD_SHARED_LIBS        OFF CACHE BOOL "" FORCE)   # static whisper + ggml
set(WHISPER_BUILD_TESTS      OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES   OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER     OFF CACHE BOOL "" FORCE)
set(GGML_CUDA                OFF CACHE BOOL "" FORCE)
set(GGML_OPENCL              OFF CACHE BOOL "" FORCE)
set(GGML_HIP                 OFF CACHE BOOL "" FORCE)
set(GGML_SYCL                OFF CACHE BOOL "" FORCE)
set(GGML_KOMPUTE             OFF CACHE BOOL "" FORCE)
set(GGML_RPC                 OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP              OFF CACHE BOOL "" FORCE)   # no OpenMP runtime dep
set(GGML_NATIVE              OFF CACHE BOOL "" FORCE)   # portable (no -march=native)

# macOS: Accelerate ships with the OS, and ggml's BLAS backend uses it for the
# encoder's matrix products, which every partial and final decode runs.  On an
# M1 Pro (tiny.en, JFK sample) the encoder took ~45% less time, with the same
# transcript.  Accelerate's BLAS interface needs macOS 13.3+.  Elsewhere there
# is no BLAS that is always present, so both stay off.
if(APPLE)
    set(TT_ACCELERATE ON)
else()
    set(TT_ACCELERATE OFF)
endif()
set(GGML_ACCELERATE          ${TT_ACCELERATE} CACHE BOOL "" FORCE)
set(GGML_BLAS                ${TT_ACCELERATE} CACHE BOOL "" FORCE)   # vendor: Apple (Accelerate)

# Apple silicon: the GPU, through Metal (WhisperDecoder::load falls back to the
# CPU).  On an M1 Pro (base.en, six short clips) decoding took 0.09x the audio's
# length instead of 0.44x, and the last text came ~0.15 s after stopping
# instead of ~0.75 s, with the same number of word errors.  The first run of a
# new build took ~15 s longer, while macOS compiled the shaders.
# The shaders are embedded in the binary, so the bundle needs no extra file.
# Not on Intel Macs, whose GPUs differ too much to rely on untested.
set(TT_METAL OFF)
if(APPLE)
    set(TT_ARCHS "${CMAKE_OSX_ARCHITECTURES}")
    if(NOT TT_ARCHS)
        set(TT_ARCHS "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    if(TT_ARCHS STREQUAL "arm64")
        set(TT_METAL ON)
    endif()
endif()
set(GGML_METAL               ${TT_METAL} CACHE BOOL "" FORCE)
set(GGML_METAL_EMBED_LIBRARY ${TT_METAL} CACHE BOOL "" FORCE)

# Windows and Linux: the GPU, through Vulkan, which NVIDIA's, AMD's and Intel's
# drivers all have.  Without a GPU (or a Vulkan loader, on Windows) the CPU
# decodes, as in a build without this.  Off by default because building it takes
# more: glslc, and the Vulkan and SPIR-V headers (BUILD.md).  CI's builds have it.
option(TRACKTYPE_VULKAN "Decode on the GPU through Vulkan (Windows, Linux)" OFF)
if(TRACKTYPE_VULKAN AND APPLE)
    message(FATAL_ERROR "TRACKTYPE_VULKAN is for Windows and Linux; macOS uses Metal.")
endif()
set(GGML_VULKAN              ${TRACKTYPE_VULKAN} CACHE BOOL "" FORCE)

# Don't run Qt autogen (moc/uic/rcc) over the whisper.cpp sources.
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)
if(TT_WHISPER_EXCLUDE)
    FetchContent_MakeAvailable(whisper)
else()
    FetchContent_GetProperties(whisper)
    if(NOT whisper_POPULATED)
        FetchContent_Populate(whisper)
        add_subdirectory(${whisper_SOURCE_DIR} ${whisper_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()
endif()
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# ── Compiler warnings and sanitizers ──────────────────────────────────────────
# For TrackType's own code: set after whisper.cpp, which they leave alone.
#   TRACKTYPE_WERROR    warnings are errors (CI; off by default, as a newer
#                       compiler may add some)
#   TRACKTYPE_SANITIZE  build with these sanitizers (GCC, Clang), stopping at
#                       the first error, e.g. address,undefined for the tests.
#                       "thread" is no use here: Qt's own locks are not built
#                       for it, so every call queued to another thread is
#                       reported as a race.
option(TRACKTYPE_WERROR "Treat compiler warnings in TrackType's code as errors" OFF)
set(TRACKTYPE_SANITIZE "" CACHE STRING "Sanitizers for TrackType's code, e.g. address,undefined")
if(MSVC)
    add_compile_options(/W3)
    if(TRACKTYPE_WERROR)
        add_compile_options(/WX)
    endif()
    if(TRACKTYPE_SANITIZE)
        message(FATAL_ERROR "TRACKTYPE_SANITIZE is for GCC and Clang.")
    endif()
else()
    add_compile_options(-Wall -Wextra)
    if(TRACKTYPE_WERROR)
        add_compile_options(-Werror)
    endif()
    if(TRACKTYPE_SANITIZE)
        add_compile_options(-fsanitize=${TRACKTYPE_SANITIZE} -fno-sanitize-recover=all
                            -fno-omit-frame-pointer)
        add_link_options(-fsanitize=${TRACKTYPE_SANITIZE})
    endif()
endif()

# ── Libraries shared by the app and the unit tests ────────────────────────────
# Each file is compiled once, here, and every test links what it needs.  Sources
# live under src/, one folder per area; each library exports its folder, so
# includes are by file name.

# The dictation pipeline, as pure logic on Qt Core only: no GUI, audio
# devices, whisper or settings, so the fast unit tests build quickly and run
# headless.  Includes the dictation session, the interfaces it drives
# (microphone, recognizer, text output) and the recognizer's thread over any
# SpeechDecoder (ThreadedSttEngine), so all of it is tested with fakes.
add_library(tracktype_core STATIC
    src/core/dictationcontroller.cpp src/core/dictationcontroller.h
                                     src/core/gpuchoice.h
    src/core/keystrokes.cpp          src/core/keystrokes.h
    src/core/languagepolicy.cpp      src/core/languagepolicy.h
    src/core/languages.cpp           src/core/languages.h
    src/core/logging.cpp             src/core/logging.h
    src/core/nonspeechfilter.cpp     src/core/nonspeechfilter.h
    src/core/pcmconverter.cpp        src/core/pcmconverter.h
                                     src/core/pcmformat.h
                                     src/core/pcmsource.h   # Q_OBJECT, no .cpp: listed for AUTOMOC
    src/core/recognitionsession.cpp  src/core/recognitionsession.h
    src/core/speechdetector.cpp      src/core/speechdetector.h
                                     src/core/speechdecoder.h
                                     src/core/sttengine.h   # Q_OBJECT, no .cpp: listed for AUTOMOC
                                     src/core/textsink.h
    src/core/textnormalizer.cpp      src/core/textnormalizer.h
    src/core/threadedsttengine.cpp   src/core/threadedsttengine.h
    src/core/transcriptprocessor.cpp src/core/transcriptprocessor.h
    src/core/typedtext.cpp           src/core/typedtext.h
    src/core/utterancesegmenter.cpp  src/core/utterancesegmenter.h
)
target_include_directories(tracktype_core PUBLIC src/core)
target_link_libraries(tracktype_core PUBLIC Qt6::Core)

# TrackType's colours and style sheets (Theme): what the windows and the
# status dot are drawn in.  Qt Core only (the sheets are resources), so the
# app's status display uses it without widgets; kept out of core, which is the
# dictation pipeline.
add_library(tracktype_theme STATIC
    src/theme/theme.cpp              src/theme/theme.h
)
target_include_directories(tracktype_theme PUBLIC src/theme)
target_link_libraries(tracktype_theme PUBLIC tracktype_core)   # logging

# Microphone capture (Qt Multimedia), read on a thread of its own.
add_library(tracktype_audio STATIC
    src/audio/audiocapture.cpp       src/audio/audiocapture.h
)
target_include_directories(tracktype_audio PUBLIC src/audio)
target_link_libraries(tracktype_audio PUBLIC tracktype_core Qt6::Multimedia)

# Speech recognition with whisper.cpp: WhisperDecoder (a SpeechDecoder) and
# WhisperSttEngine, the ThreadedSttEngine (core) that loads it.  What to decode
# and when is RecognitionSession's (core).
add_library(tracktype_stt STATIC
    src/stt/whisperdecoder.cpp       src/stt/whisperdecoder.h
    src/stt/whisperengine.cpp        src/stt/whisperengine.h
)
target_include_directories(tracktype_stt PUBLIC src/stt)
target_link_libraries(tracktype_stt PUBLIC tracktype_core whisper)
if(TT_METAL)
    target_compile_definitions(tracktype_stt PRIVATE TRACKTYPE_METAL)
endif()
if(TRACKTYPE_VULKAN)
    target_compile_definitions(tracktype_stt PRIVATE TRACKTYPE_VULKAN)
    if(MSVC)
        # vulkan-1.dll comes with the graphics driver.  Loaded only when used, so
        # that TrackType starts without it (WhisperDecoder checks first).
        target_link_libraries(tracktype_stt INTERFACE delayimp)
        target_link_options(tracktype_stt INTERFACE /DELAYLOAD:vulkan-1.dll)
    endif()
endif()

# Speech models: the catalog of those on offer (ModelCatalog), and finding a
# model file on disk or downloading and verifying it (Qt Network, which only
# the downloader's source uses, so it stays private).
add_library(tracktype_models STATIC
    src/models/modelcatalog.cpp      src/models/modelcatalog.h
    src/models/modeldownloader.cpp   src/models/modeldownloader.h
    src/models/modelprovisioner.cpp  src/models/modelprovisioner.h
)
target_include_directories(tracktype_models PUBLIC src/models)
target_link_libraries(tracktype_models PUBLIC tracktype_core)   # logging
target_link_libraries(tracktype_models PRIVATE Qt6::Network)

# The user's preferences (AppSettings) and the window's saved state: what they
# are, the rules that tie them together, and how they are stored.  Qt Core
# only.  Built on the pipeline's types (injection mode, voice commands,
# language tables) and the model catalog.
add_library(tracktype_settings STATIC
    src/settings/appsettings.cpp     src/settings/appsettings.h
)
target_include_directories(tracktype_settings PUBLIC src/settings)
target_link_libraries(tracktype_settings PUBLIC tracktype_core tracktype_models)

# Typing into the focused window, all but the OS's key presses, so it is
# tested on every platform (the clipboard on the offscreen one): TextInjector
# and its modes, clipboard paste, and the plan the X11 backend types by.  The
# KeyboardOutput for each OS (textinjector_<os>) is built into the app.
add_library(tracktype_inject STATIC
    src/inject/clipboardpaste.cpp    src/inject/clipboardpaste.h
    src/inject/textinjector.cpp      src/inject/textinjector.h
    src/inject/x11typing.cpp         src/inject/x11typing.h
)
target_include_directories(tracktype_inject PUBLIC src/inject)
target_link_libraries(tracktype_inject PUBLIC tracktype_core Qt6::Gui)

# Whether a newer version has been released (Qt Network, kept private).
add_library(tracktype_update STATIC
    src/update/updatechecker.cpp     src/update/updatechecker.h
)
target_include_directories(tracktype_update PUBLIC src/update)
target_link_libraries(tracktype_update PUBLIC tracktype_core PRIVATE Qt6::Network)

# The app without its windows: settings loaded, applied to the pipeline and
# saved, the model to provision and load, what the controls do, and the OS kept
# in step with the settings (SystemIntegration: hotkey, launch at login, UI
# language).  Talks to the microphone, recognizer, focused window and OS
# through interfaces or handed-in calls, so it is tested with fakes.
# (Application, in the same folder, builds the real parts and is built into
# the app below.)
add_library(tracktype_app STATIC
    src/app/appcontroller.cpp        src/app/appcontroller.h
    src/app/statusdisplay.cpp        src/app/statusdisplay.h
    src/app/systemintegration.cpp    src/app/systemintegration.h
    src/app/transcripthistory.cpp    src/app/transcripthistory.h
)
target_include_directories(tracktype_app PUBLIC src/app)
# Gui for QKeySequence (the hotkey SystemIntegration registers and names).
target_link_libraries(tracktype_app PUBLIC tracktype_core tracktype_models tracktype_settings tracktype_theme Qt6::Gui)

# The windows: the floating toolbar (MainWindow) with its tray menu, preview,
# level meter and the model's dialogs, the Settings dialog and its widgets,
# the UI language, docking the toolbar to a screen edge.  They talk to the app
# through AppController alone, so they are tested over one with fakes, on the
# offscreen platform.
add_library(tracktype_ui STATIC
    src/ui/commandseditor.cpp        src/ui/commandseditor.h
    src/ui/edgedock.cpp              src/ui/edgedock.h
    src/ui/historydialog.cpp         src/ui/historydialog.h
    src/ui/levelmeter.cpp            src/ui/levelmeter.h
    src/ui/mainwindow.cpp            src/ui/mainwindow.h
    src/ui/modeldialogs.cpp          src/ui/modeldialogs.h
    src/ui/settingsdialog.cpp        src/ui/settingsdialog.h
    src/ui/setupdialog.cpp           src/ui/setupdialog.h
    src/ui/transcriptpreview.cpp     src/ui/transcriptpreview.h
    src/ui/traymenu.cpp              src/ui/traymenu.h
    src/ui/uilanguage.cpp            src/ui/uilanguage.h
    src/ui/windowdragresize.cpp      src/ui/windowdragresize.h
)
target_include_directories(tracktype_ui PUBLIC src/ui)
# Settings draws the logo (Svg).  The microphones it lists are passed in, so
# it needs no audio library; the start/stop cue is Application's.
target_link_libraries(tracktype_ui PUBLIC tracktype_app tracktype_settings tracktype_theme Qt6::Widgets Qt6::Svg)
target_link_libraries(tracktype_ui PRIVATE
    tracktype_platform   # what the windows need of the OS (uiplatform)
    tracktype_version)   # Settings' version line

# The global hotkey and launch at login, one file per OS (<name>_win.cpp,
# <name>_mac.mm, <name>_linux.cpp) behind a shared header; only the target
# platform's files are compiled.  The hotkey's key mapping is tested on each,
# and what launch at login writes (loginentry) on all.
# Also what the windows need of the OS (uiplatform), which only macOS has any of.
add_library(tracktype_platform STATIC
    src/platform/globalhotkey.cpp    src/platform/globalhotkey.h
                                     src/platform/launchonstartup.h
    src/platform/loginentry.cpp      src/platform/loginentry.h
                                     src/platform/uiplatform.h
)
target_include_directories(tracktype_platform PUBLIC src/platform)
target_link_libraries(tracktype_platform PUBLIC Qt6::Gui)
if(WIN32)
    target_sources(tracktype_platform PRIVATE
        src/platform/globalhotkey_win.cpp
        src/platform/launchonstartup_win.cpp
        src/platform/uiplatform_other.cpp)
    target_link_libraries(tracktype_platform PUBLIC user32)   # RegisterHotKey, VkKeyScanW
elseif(APPLE)
    target_sources(tracktype_platform PRIVATE
        src/platform/globalhotkey_mac.mm
        src/platform/launchonstartup_mac.cpp
        src/platform/uiplatform_mac.mm)
    find_library(CARBON Carbon REQUIRED)   # RegisterEventHotKey
    find_library(APPKIT AppKit REQUIRED)   # NSWindow (uiplatform)
    target_link_libraries(tracktype_platform PUBLIC ${CARBON} ${APPKIT})
    target_link_libraries(tracktype_platform PRIVATE Qt6::Widgets)   # uiplatform
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(tracktype_platform PRIVATE
        src/platform/globalhotkey_linux.cpp
        src/platform/launchonstartup_linux.cpp
        src/platform/portal_linux.cpp        src/platform/portal_linux.h
        src/platform/portalrequest_linux.h
        src/platform/uiplatform_other.cpp)
    find_package(X11 REQUIRED)
    find_package(Qt6 6.2 REQUIRED COMPONENTS DBus)   # the desktop portals
    target_link_libraries(tracktype_platform PUBLIC X11::X11 Qt6::DBus)   # X11: XGrabKey
    target_link_libraries(tracktype_platform PRIVATE tracktype_core)      # logging
else()
    message(FATAL_ERROR "TrackType supports Windows, macOS and Linux, not ${CMAKE_SYSTEM_NAME}.")
endif()

# ── The app ───────────────────────────────────────────────────────────────────
# What only the app has: the composition root (Application, which names the
# real microphone, recognizer, keyboard and sound), the resources and the
# KeyboardOutput for this OS.  Everything else comes from the libraries above.
set(SOURCES
    src/main.cpp
    src/app/application.cpp
    resources.qrc
)

set(HEADERS
    src/app/application.h
)

# ── Per-platform backends ─────────────────────────────────────────────────────
# The KeyboardOutput TextInjector presses keys through has one file per OS
# (textinjector_win.cpp, _mac.mm, _linux.cpp), like tracktype_platform above;
# only the target platform's file is compiled, so the code needs no per-OS #if.
if(WIN32)
    list(APPEND SOURCES src/inject/textinjector_win.cpp)
elseif(APPLE)
    list(APPEND SOURCES src/inject/textinjector_mac.mm)
else()   # Linux (anything else stopped at tracktype_platform)
    list(APPEND SOURCES src/inject/textinjector_linux.cpp)
endif()

if(WIN32)
    configure_file(app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
    add_executable(TrackType WIN32 ${SOURCES} ${HEADERS} "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
elseif(APPLE)
    set(MACOSX_ICON icons/TrackType.icns)
    set_source_files_properties(${MACOSX_ICON} PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources)
    add_executable(TrackType MACOSX_BUNDLE ${SOURCES} ${HEADERS} ${MACOSX_ICON})
    set_target_properties(TrackType PROPERTIES
        MACOSX_BUNDLE_ICON_FILE TrackType.icns
        MACOSX_BUNDLE_GUI_IDENTIFIER com.optitrack.tracktype
        MACOSX_BUNDLE_BUNDLE_NAME TrackType
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        # Custom Info.plist: declares NSMicrophoneUsageDescription for dictation.
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/installer/Info.plist.in)
else()
    add_executable(TrackType ${SOURCES} ${HEADERS})
endif()

target_link_libraries(TrackType PRIVATE
    tracktype_app
    tracktype_core
    tracktype_audio
    tracktype_stt
    tracktype_theme
    tracktype_inject
    tracktype_models
    tracktype_settings
    tracktype_platform
    tracktype_ui
    tracktype_update
    tracktype_version
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Svg
    Qt6::Network
    Qt6::Multimedia   # the start/stop cue (QSoundEffect)
)

if(WIN32)
    target_link_libraries(TrackType PRIVATE user32)
elseif(APPLE)
    find_library(APP_SERVICES ApplicationServices REQUIRED)
    target_link_libraries(TrackType PRIVATE ${APP_SERVICES} ${APPKIT})   # APPKIT: tracktype_platform
else()   # Linux (X11 was found for tracktype_platform)
    if(NOT X11_Xtst_FOUND)
        message(FATAL_ERROR "libXtst not found. Install libxtst-dev (Debian/Ubuntu) or libXtst-devel (Fedora).")
    endif()
    target_link_libraries(TrackType PRIVATE X11::X11 X11::Xtst)
endif()

install(TARGETS TrackType DESTINATION bin)

# ── Linux: desktop integration ────────────────────────────────────────────────
if(UNIX AND NOT APPLE)
    install(FILES installer/TrackType.desktop
            DESTINATION share/applications)
    install(FILES icons/app.svg
            DESTINATION share/icons/hicolor/scalable/apps
            RENAME TrackType.svg)

    # The binary installs as "TrackType" (matching the macOS/Windows target and
    # the desktop launcher's Exec=/StartupWMClass=), but the Debian package and
    # the command users type are lowercase "tracktype".  Ship a relative
    # lowercase symlink so `tracktype` works from a terminal too; the .desktop
    # launcher keeps using the capitalised binary.
    install(CODE "
        execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink
            TrackType \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/bin/tracktype\")
    ")
endif()

option(BUILD_TESTS "Build unit tests" OFF)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ── Translations ──────────────────────────────────────────────────────────────
# Every translations/tracktype_<code>.ts, found here rather than listed: adding
# a language is its .ts file plus its row in Languages::ui() (languages.cpp),
# and tst_languages checks the two agree.  tst_translations checks that each
# has every text.
file(GLOB TS_FILES CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" translations/tracktype_*.ts)

# Compiled by lrelease and embedded as :/translations/tracktype_<code>.qm
# (UiLanguage::loadTranslator, uilanguage.cpp).
#
# Building the target update_translations brings the .ts files up to date with
# the texts in the source, most of which are in the libraries.  Qt before 6.7
# looks for them in the app target alone, hence SOURCES; newer ones look in
# every target (tests/CMakeLists.txt leaves the tests out).
file(GLOB_RECURSE TRANSLATED_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
qt_add_translations(TrackType
    TS_FILES         ${TS_FILES}
    SOURCES          ${TRANSLATED_SOURCES}
    LUPDATE_OPTIONS  -locations none
    RESOURCE_PREFIX  "/translations"
    LRELEASE_OPTIONS -silent
)

# ── Packaging: Debian/Ubuntu .deb ─────────────────────────────────────────────
# The .deb installs to /usr.
# The AppImage (built separately in CI) remains the portable cross-distro option.
if(UNIX AND NOT APPLE)
    set(CPACK_PACKAGE_NAME "tracktype")
    set(CPACK_PACKAGE_VENDOR "TrackType")
    set(CPACK_PACKAGE_CONTACT "TrackType <noreply@tracktype.app>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Voice-to-text dictation tool")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_GENERATOR "DEB")

    # Auto-derive linked-library dependencies from the binary.
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")

    include(CPack)
endif()
