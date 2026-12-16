cmake_minimum_required(VERSION 3.16)
project(TrackType VERSION 0.9.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ── Qt ────────────────────────────────────────────────────────────────────────
# Qt 6 only: audio capture needs QAudioSource / QMediaDevices (Qt 6.2+).
find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Svg Multimedia Network)
find_package(Qt6 OPTIONAL_COMPONENTS LinguistTools QUIET)
message(STATUS "TrackType: building with Qt6 ${Qt6_VERSION}")

# ── whisper.cpp (vendored, third_party/whisper) ───────────────────────────────
# Built as a static library, CPU-only — all GPU/accelerator backends and the
# upstream examples/tests are disabled before pulling the project in.  Linking
# the `whisper` target transitively provides ggml and the whisper.h include path.
#
# These are forced CACHE values (not plain variables) so they win regardless of
# the policy version (CMP0077) in effect inside the vendored subproject.
set(BUILD_SHARED_LIBS        OFF CACHE BOOL "" FORCE)   # static whisper + ggml
set(WHISPER_BUILD_TESTS      OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES   OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER     OFF CACHE BOOL "" FORCE)
set(GGML_METAL               OFF CACHE BOOL "" FORCE)   # no Apple GPU
set(GGML_METAL_EMBED_LIBRARY OFF CACHE BOOL "" FORCE)
set(GGML_ACCELERATE          OFF CACHE BOOL "" FORCE)
set(GGML_CUDA                OFF CACHE BOOL "" FORCE)
set(GGML_VULKAN              OFF CACHE BOOL "" FORCE)
set(GGML_OPENCL              OFF CACHE BOOL "" FORCE)
set(GGML_HIP                 OFF CACHE BOOL "" FORCE)
set(GGML_SYCL                OFF CACHE BOOL "" FORCE)
set(GGML_KOMPUTE             OFF CACHE BOOL "" FORCE)
set(GGML_RPC                 OFF CACHE BOOL "" FORCE)
set(GGML_BLAS                OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP              OFF CACHE BOOL "" FORCE)   # no OpenMP runtime dep
set(GGML_NATIVE              OFF CACHE BOOL "" FORCE)   # portable (no -march=native)

# Don't run Qt autogen (moc/uic/rcc) over the vendored C/C++ sources.
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)
add_subdirectory(third_party/whisper)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# ── Libraries shared by the app and the unit tests ────────────────────────────
# Each file is compiled once, here, and every test links what it needs.

# Pure logic on Qt Core only: no GUI, audio devices or whisper, so the fast unit
# tests build quickly and run headless.  Includes the dictation session and the
# interfaces it drives (microphone, recognizer, text output), so it is tested
# with fakes.
add_library(tracktype_core STATIC
    appsettings.cpp         appsettings.h
    dictationcontroller.cpp dictationcontroller.h
    languagepolicy.cpp      languagepolicy.h
    languages.cpp           languages.h
    modelmanager.cpp        modelmanager.h
    nonspeechfilter.cpp     nonspeechfilter.h
    pcmconverter.cpp        pcmconverter.h
                            pcmformat.h
                            pcmsource.h   # Q_OBJECT, no .cpp: listed for AUTOMOC
    speechdetector.cpp      speechdetector.h
                            sttengine.h   # Q_OBJECT, no .cpp: listed for AUTOMOC
                            textsink.h
    textnormalizer.cpp      textnormalizer.h
    theme.cpp               theme.h
    transcriptprocessor.cpp transcriptprocessor.h
    utterancesegmenter.cpp  utterancesegmenter.h
)
target_include_directories(tracktype_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tracktype_core PUBLIC Qt6::Core)

# Microphone capture (Qt Multimedia).
add_library(tracktype_audio STATIC
    audiocapture.cpp        audiocapture.h
)
target_link_libraries(tracktype_audio PUBLIC tracktype_core Qt6::Multimedia)

# Speech recognition: whisper.cpp behind the SttEngine interface (in core).
add_library(tracktype_stt STATIC
    whisperengine.cpp       whisperengine.h
)
target_link_libraries(tracktype_stt PUBLIC tracktype_core whisper)

# Speech model files: find one on disk or download and verify it (Qt Network).
add_library(tracktype_models STATIC
    modeldownloader.cpp     modeldownloader.h
    modelprovisioner.cpp    modelprovisioner.h
)
target_link_libraries(tracktype_models PUBLIC tracktype_core Qt6::Network)

# Text-injection pieces that need Qt Gui but no OS input APIs, so they are
# tested on the offscreen platform.  (The keystroke backends stay in the app.)
add_library(tracktype_inject STATIC
    clipboardpaste.cpp      clipboardpaste.h
)
target_link_libraries(tracktype_inject PUBLIC tracktype_core Qt6::Gui)

# ── The app ───────────────────────────────────────────────────────────────────
set(SOURCES
    main.cpp
    mainwindow.cpp
    textinjector.cpp
    globalhotkey.cpp
    transcriptpreview.cpp
    settingsdialog.cpp
    edgedock.cpp
    levelmeter.cpp
    translations/tsparser.cpp
    resources.qrc
)

set(HEADERS
    mainwindow.h
    textinjector.h
    globalhotkey.h
    transcriptpreview.h
    settingsdialog.h
    launchonstartup.h
    edgedock.h
    levelmeter.h
)

# ── Per-platform backends ─────────────────────────────────────────────────────
# Text injection, the global hotkey and launch-at-login have one file per OS
# (<name>_win.cpp, <name>_mac.mm, <name>_linux.cpp) behind a shared header; only
# the target platform's files are compiled, so the code needs no per-OS #if.
if(WIN32)
    list(APPEND SOURCES
        textinjector_win.cpp    globalhotkey_win.cpp    launchonstartup_win.cpp)
elseif(APPLE)
    list(APPEND SOURCES
        textinjector_mac.mm     globalhotkey_mac.mm     launchonstartup_mac.cpp
        macos_utils.mm)
    list(APPEND HEADERS macos_utils.h)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND SOURCES
        textinjector_linux.cpp  globalhotkey_linux.cpp  launchonstartup_linux.cpp)
else()
    message(FATAL_ERROR "TrackType supports Windows, macOS and Linux, not ${CMAKE_SYSTEM_NAME}.")
endif()

if(WIN32)
    if(NOT DEFINED BUILD_NUMBER)
        set(BUILD_NUMBER 0)
    endif()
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
    tracktype_core
    tracktype_audio
    tracktype_stt
    tracktype_inject
    tracktype_models
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Svg
    Qt6::Network
    Qt6::Multimedia   # the start/stop cue (QSoundEffect)
)

# The app's version comes from project(VERSION) above: main() hands it to Qt
# (QCoreApplication::applicationVersion), and app.rc and the macOS bundle use
# PROJECT_VERSION too.  Only the WiX files (installer/*.wxs) still repeat it.
target_compile_definitions(TrackType PRIVATE TRACKTYPE_VERSION="${PROJECT_VERSION}")

if(DEFINED BUILD_NUMBER)
    target_compile_definitions(TrackType PRIVATE BUILD_NUMBER=${BUILD_NUMBER})
endif()

if(WIN32)
    target_link_libraries(TrackType PRIVATE user32)
elseif(APPLE)
    find_library(APP_SERVICES ApplicationServices REQUIRED)
    find_library(APPKIT AppKit REQUIRED)
    find_library(CARBON Carbon REQUIRED)   # RegisterEventHotKey (global hotkey)
    target_link_libraries(TrackType PRIVATE ${APP_SERVICES} ${APPKIT} ${CARBON})
else()   # Linux (anything else stopped at the per-platform sources above)
    find_package(X11 REQUIRED)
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
# and tst_languages checks the two agree.
file(GLOB TS_FILES CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" translations/tracktype_*.ts)

# Embedded as :/translations/tracktype_<code>.ts and parsed at runtime by
# TsTranslator — no lrelease required for the build.
qt_add_resources(TrackType "translations"
    PREFIX "/translations"
    BASE   "translations"
    FILES  ${TS_FILES}
)
# If LinguistTools ARE available, also compile .qm files for faster startup.
if(Qt6LinguistTools_FOUND)
    qt_add_lrelease(TrackType
        TS_FILES ${TS_FILES}
        QM_FILES_OUTPUT_VARIABLE QM_FILES
    )

    add_custom_command(TARGET TrackType POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:TrackType>/translations"
        VERBATIM
    )
    foreach(QM_FILE IN LISTS QM_FILES)
        add_custom_command(TARGET TrackType POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${QM_FILE}" "$<TARGET_FILE_DIR:TrackType>/translations/"
            VERBATIM
        )
    endforeach()
    install(FILES ${QM_FILES} DESTINATION bin/translations)
endif()

# ── Packaging: Debian/Ubuntu .deb ─────────────────────────────────────────────
# The .deb installs to /usr and pulls in the on-screen keyboard via Recommends.
# The AppImage (built separately in CI) remains the portable cross-distro option.
if(UNIX AND NOT APPLE)
    set(CPACK_PACKAGE_NAME "tracktype")
    set(CPACK_PACKAGE_VENDOR "TrackType")
    set(CPACK_PACKAGE_CONTACT "TrackType <noreply@tracktype.app>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Voice-to-text dictation tool")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_GENERATOR "DEB")

    # Auto-derive linked-library dependencies from the binary; recommend the
    # on-screen keyboard and polkit (pkexec, used by Settings to install the
    # keyboard when none is present), which shared-library scanning misses.
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "onboard, policykit-1")
    set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")

    include(CPack)
endif()
