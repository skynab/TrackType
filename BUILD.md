# Building TrackType

TrackType is a Qt 6 (C++17) app that uses **whisper.cpp** for on-device
speech-to-text. Recognition uses the GPU through Metal on Apple silicon and through
Vulkan on Windows and Linux (in CI's builds; see [below](#gpu-on-windows-and-linux)),
and the CPU otherwise. The first launch of a new build on Apple silicon can
take some seconds longer to load the model, while macOS compiles the GPU code.

## Prerequisites

| Platform | Toolchain | Qt | Notes |
|---|---|---|---|
| Windows | MSVC 2019+ | Qt 6.2+ (Multimedia, Network, Svg) | WiX 4 only needed for the installer |
| macOS | Xcode 14.3+ | Qt 6.2+ | links Carbon (global hotkey) + ApplicationServices; whisper uses Accelerate (macOS 13.3+) |
| Linux | GCC/Clang, CMake 3.16+ | Qt 6.2+ | `libx11-dev`, `libxtst-dev` (X11/XTest injection + hotkey) |

whisper.cpp (v1.9.1) is downloaded by CMake when it configures a build folder,
checked against a pinned SHA-256, and built as a static library; no system
package is needed. To configure without network access, unpack the
[v1.9.1 source](https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v1.9.1.tar.gz)
somewhere and pass `-DFETCHCONTENT_SOURCE_DIR_WHISPER=/path/to/whisper.cpp-1.9.1`.

## Build

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The binary is `build/TrackType` (Linux), `build/TrackType.app` (macOS), or
`build/Release/TrackType.exe` (Windows).

### GPU on Windows and Linux

`-DTRACKTYPE_VULKAN=ON` builds in Vulkan, which NVIDIA's, AMD's and Intel's drivers
have. It is off by default because it needs more to build: `glslc`, the Vulkan
loader and recent Vulkan and SPIR-V headers, all part of the
[Vulkan SDK](https://vulkan.lunarg.com/). CI takes them from conda-forge.

Where there is no usable GPU, TrackType decodes on the CPU. If a graphics driver
misbehaves, set the environment variable `GGML_DISABLE_VULKAN=1` to do the same.
With several GPUs, it takes the first with memory of its own before an integrated one.

What CI cannot check, real graphics drivers and Wayland desktops, is listed in
[tests/MANUAL.md](tests/MANUAL.md), to go through before a release.

## Tests

```sh
cmake -B build-tests -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tests --config Debug --parallel
ctest --test-dir build-tests --output-on-failure
```

- All but the two below are fast and run headless everywhere (set
  `QT_QPA_PLATFORM=offscreen`). They do not link whisper.cpp, so you can build
  them without compiling it, as CI does:

  ```sh
  cmake --build build-tests --config Debug --parallel --target tracktype_fast_tests
  ctest --test-dir build-tests -C Debug -E "Whisper|DictationEval" --output-on-failure
  ```
- The `Whisper` end-to-end test (WAV → engine → processor) only runs when a model
  and WAV are provided, so it is skipped unless you point it at them.  The clip
  comes with the whisper.cpp sources in the build folder (CI does the same):

  ```sh
  TRACKTYPE_TEST_MODEL=/path/ggml-tiny.en.bin \
  TRACKTYPE_TEST_WAV=build-tests/_deps/whisper-src/samples/jfk.wav \
  ctest --test-dir build-tests -R Whisper --output-on-failure
  ```
- The `Portal` test (Linux) needs a D-Bus session, else it skips: run `ctest` under
  `dbus-run-session --`. It uses a fake portal, not your desktop's.
- `DictationEval` measures dictation accuracy (word error rate) over a folder of
  your own recorded clips. It is skipped unless `TRACKTYPE_TEST_MODEL` and
  `TRACKTYPE_EVAL_DIR` are set. See [tests/eval/README.md](tests/eval/README.md)
  for how to record clips and read the results.

### Warnings and sanitizers

TrackType's own code builds with `-Wall -Wextra` (`/W3` with MSVC). Two CMake
options make a build stricter:

| Option | What it does |
|---|---|
| `-DTRACKTYPE_WERROR=ON` | warnings are errors |
| `-DTRACKTYPE_SANITIZE=address,undefined` | finds memory errors and undefined behaviour as the tests run (GCC, Clang) |

CI uses the first everywhere, and both for the macOS tests.

## Speech model

On first run the app downloads `ggml-base.en.bin` into the per-user data
directory (`QStandardPaths::AppLocalDataLocation/models/`) with a progress
dialog and SHA-256 verification; if offline it reports the failure and continues.
You can also put one of the catalog's model files there by hand (an offline
install, say), or pick a different model in **Settings → Speech model**.  The
Large model is offered on Apple silicon, and in builds with Vulkan where there is a
graphics card with about 4 GB of its own memory or more: it is too slow without one.  Any
other whisper model in ggml format can go there too, as a `.bin` file of any
name: Settings lists it by file name the next time it opens.  TrackType has
nothing to check such a file against, so it is used as it is.  While a chosen one
is missing the default model is used; your choice is kept, and used again once
the file is back.  The folder is:

| Platform | Models folder |
|---|---|
| Windows | `%LOCALAPPDATA%\TrackType\TrackType\models` |
| macOS | `~/Library/Application Support/TrackType/TrackType/models` |
| Linux | `~/.local/share/TrackType/TrackType/models` |

A catalog model whose size differs from the catalog's is not loaded (a
truncated copy can load and decode garbage); the app says so and offers
**Download Again**, which replaces it once a new copy is verified.  The same
offer follows a failed download and a catalog model the recognizer cannot load.

## Microphone & input permissions

| Platform | Microphone | Typing into other apps |
|---|---|---|
| Windows | granted on first capture | none needed |
| macOS | **Microphone** prompt (declared via `NSMicrophoneUsageDescription`) | **Accessibility** must be granted in System Settings → Privacy & Security → Accessibility |
| Linux | none (PulseAudio/PipeWire) | X11/XWayland for XTest. With no X display, write access to `/dev/uinput` (see below) |

In a Wayland session whose desktop has the RemoteDesktop portal, TrackType types
through that: the desktop asks you to allow it the first time you dictate. The
hotkey uses the GlobalShortcuts portal likewise. Without them, or if you refuse,
TrackType types through XTest whenever an X display is available. Only
when there is none does it fall back to `/dev/uinput`, for both typing and the
clipboard-paste Ctrl+V. Most distributions let only root write to `/dev/uinput`,
and TrackType does not change that: a rule that opens it to the session user lets
every program in that session synthesize keystrokes. Without that access,
TrackType does not start dictating and says why.

## Logs

Each part of the app logs under its own category (`src/core/logging.h`):

| Category | On by default from | What |
|---|---|---|
| `tracktype.audio` | info | the microphone and the format it delivers |
| `tracktype.stt` | info | models loading, recognition errors, falling behind |
| `tracktype.whisper` | warning | whisper.cpp and ggml's own messages |
| `tracktype.models` | info | model files found, downloaded or refused |
| `tracktype.hotkey` | info | the global hotkey's registration |
| `tracktype.login` | info | launching at login: an entry that could not be written or removed |
| `tracktype.inject` | info | typing into other apps (missing permissions, no X display) |
| `tracktype.portal` | info | on Wayland, the desktop portals for the hotkey and typing |
| `tracktype.update` | info | checks for a newer version |
| `tracktype.ui` | info | style sheets and translations |
| `tracktype.transcript` | off | what was dictated; private, so only when asked for |

Turn on more with `QT_LOGGING_RULES`, for example:

```bash
QT_LOGGING_RULES="tracktype.*.debug=true;tracktype.whisper.info=true" ./TrackType.app/Contents/MacOS/TrackType
```

Started from a terminal, the app logs to it. Otherwise Qt sends the logs to the
system: Console.app on macOS, a debugger or DebugView on Windows, the journal
(or stderr) on Linux.

## Packaging

CI (`.github/workflows/build.yml`) produces per-platform artifacts:
`TrackType-Windows-Setup.exe` (WiX bundle), `TrackType-macOS.dmg` (macdeployqt),
`TrackType-Linux.AppImage` and a `tracktype` `.deb`.

The DMG is for Apple silicon, with macOS 13.3 or later (`CMAKE_OSX_DEPLOYMENT_TARGET`
in `CMakeLists.txt`). To make one that runs on other Macs, build with
[Qt's own installer](https://www.qt.io/download-qt-installer)'s Qt: Homebrew's needs
the macOS it was installed on, or a newer one. CI checks its app with a script that you
can run on yours too, after `macdeployqt`:

```sh
.github/scripts/check-macos-app.sh build/TrackType.app
```

### Releasing

1. Set the new version in `project(TrackType VERSION …)` in `CMakeLists.txt`, and
   commit and push it.
2. Tag that commit with `v` and the version, and push the tag:

   ```sh
   git tag v0.9.0
   git push origin v0.9.0
   ```

3. CI builds and tests it, and puts the packages and their checksums in a draft
   release on GitHub. It stops at once if the tag and the version differ.
4. Go through [tests/MANUAL.md](tests/MANUAL.md) with those packages, edit the notes,
   and publish the draft. From then on, TrackType tells its users of the new version.

The packages are not signed: Windows and macOS warn about them when they are first
opened.
