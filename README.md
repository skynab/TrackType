# TrackType

A cross-platform **voice-to-text dictation tool** for Windows, macOS, and Linux,
built in C++17 + Qt6. Speak into your microphone and TrackType types what you say
into whatever application currently has keyboard focus — your editor, browser,
chat window, or anywhere else you can type.

> **Status:** TrackType is being rebuilt from the cross-platform desktop
> skeleton of a former dwell-clicker (TrackClick). The shared foundation —
> frameless always-on-top toolbar, system tray, persistent settings, live
> multilingual UI, and the Windows/macOS/Linux build & packaging pipeline — is in
> place. The dictation engine (microphone capture → speech recognition → text
> injection) is being added incrementally. The build/requirements/structure
> sections below track the current code.

## Planned features

- **Speak to type** — dictate into any focused application
- **Floating toolbar** — frameless, always-on-top, draggable
- **Push-to-talk / toggle** — start and stop dictation by button or global hotkey
- **Live transcript preview** — see partial results before they're committed
- **Special words → characters** — say "brackets" to insert `[ ]`, "new line"
  for a line break, etc. (user-editable command map)
- **Multilingual UI** — English, Čeština, Français, Español, 中文简体, 日本語,
  한국어, and more; language switches live without restart
- **System tray** — minimize to tray; double-click to restore
- **Persistent settings** — window position and all preferences saved across sessions

## Requirements

| Platform | Requirement |
|---|---|
| All | Qt 6.2+, CMake 3.16+, C++17 compiler |
| Windows | MSVC 2019+ or MinGW-w64 |
| macOS | Xcode 13+; grant **Accessibility** permission so TrackType can type into other apps (and **Microphone** permission for dictation) |
| Linux | `libx11-dev` + `libxtst-dev` (Debian/Ubuntu) or `libX11-devel` + `libXtst-devel` (Fedora/RHEL); X11/XWayland required |

### Text injection & permissions

Recognized speech is typed into whatever window currently has focus
(`TextInjector`). Backends and their requirements:

| Platform | How text is injected | Requirement / limitation |
|---|---|---|
| Windows | `SendInput` with `KEYEVENTF_UNICODE` — layout-independent Unicode | none |
| macOS | `CGEventKeyboardSetUnicodeString` + `CGEventPost` | **Accessibility permission is required** (System Settings → Privacy & Security → Accessibility). Without it, keystrokes are silently dropped. |
| Linux (X11 / XWayland) | XTest, remapping a spare keycode per character for full Unicode | works for X11 apps and XWayland clients |
| Linux (no X display) | uinput fallback (ASCII only), used only when no X display is available — Wayland blocks synthetic XTest input to native clients | needs **write access to `/dev/uinput`**, which most distributions give only to root, and TrackType does not set it up. Without it nothing is typed. With it, use **clipboard-paste** mode for full Unicode. |

**Clipboard-paste mode** (Settings → *Type text by: Clipboard paste*) puts each
result on the clipboard and synthesizes Ctrl/Cmd+V. Use it where per-character
injection is unreliable (no X display, some Electron/Java apps). The Ctrl+V goes
through the same backend as typing, so with no X display it also needs
`/dev/uinput` access. The previous clipboard contents are restored shortly after
each paste.

**Global hotkey** (Settings → *Dictation hotkey*) toggles dictation from any app
via a system-wide shortcut, with an optional push-to-talk (hold) mode. It uses
`RegisterHotKey` (Windows), Carbon `RegisterEventHotKey` (macOS), and `XGrabKey`
(Linux, X11/XWayland — pure Wayland has no global-hotkey API). Note: on Windows,
`RegisterHotKey` reports only key-press, so push-to-talk there behaves like
toggle.

## Using TrackType

1. **First run** downloads a small speech model (`ggml-base.en`) — see
   [BUILD.md](BUILD.md#speech-model). Grant the microphone (and, on macOS,
   Accessibility) permission when prompted.
2. **Start dictating** by clicking the mic **Dictate** toggle in the toolbar, the
   tray menu (*Start Dictation*), or the global **hotkey** (Settings → *Dictation
   hotkey*; toggle or push-to-talk). The toolbar dot shows state: grey idle,
   green listening, blue transcribing, orange injecting, amber paused, red error.
3. **Recognized speech is typed** into whatever window has focus. A preview popup
   shows the in-progress text before it is committed.
4. **Pause / Resume** (tray) keeps the engine warm but stops typing; **Undo Last
   Injection** removes the last committed text.
5. **Voice commands** (Settings → *Voice commands*) map a spoken phrase to output
   text — built in: *"new line"* → newline, *"period"* → `.`, *"brackets"* →
   `[]` with the caret placed between. The table is editable and saved; the
   `{|}` marker in an output positions the caret. This is the seam the full
   command system will build on.

See [BUILD.md](BUILD.md) for building, tests, model setup, and per-OS permissions.

## Build

```bash
git clone <this repo>
cd TrackType

cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

# Run
./build/TrackType              # Linux/macOS
.\build\Release\TrackType.exe  # Windows
```

To specify a custom Qt installation:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x.x/gcc_64
```

### Running the tests

```bash
cmake -B build-tests -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tests --parallel
ctest --test-dir build-tests --output-on-failure
```

## Translations

All translation `.ts` files in `translations/` are embedded directly in the binary
(CMake finds them; see `CMakeLists.txt`) and parsed at runtime — **no external tools are required** for any
language to work. If Qt LinguistTools (`lrelease`) happen to be installed, CMake
also compiles the `.ts` files to binary `.qm` format, which loads slightly faster.

Translation files are searched in this order at startup and on every language
switch (first match wins):

| Priority | Location | Notes |
|---|---|---|
| 1 | `<user-data>/translations/` | Drop a file here to override the bundled copy |
| 2 | `<binary>/translations/` | Shipped alongside the executable |
| 3 | `<binary>/../translations/` | macOS app bundle |
| 4 | Embedded in binary | Built-in fallback, always present |

**User-data paths by platform:**

| Platform | Path |
|---|---|
| macOS | `~/Library/Application Support/TrackType/translations/` |
| Windows | `%LOCALAPPDATA%\TrackType\TrackType\translations\` |
| Linux | `~/.local/share/TrackType/translations/` |

Place a file named `tracktype_<code>.ts` (e.g. `tracktype_fr.ts`) in that
directory; the app picks it up the next time that language is selected — no
restart or rebuild needed. A compiled `.qm` file of the same stem also works and
loads slightly faster.

### Adding a new language

1. Create `translations/tracktype_<code>.ts` following the format of an existing file.
   CMake picks it up: it is embedded in the binary and, when LinguistTools are
   available, compiled to a `.qm` file.
2. Add the code and the language's own name for itself to `Languages::ui()` in
   `languages.cpp`; that list fills the language picker in Settings.

`tst_languages` fails if a `.ts` file has no entry in `Languages::ui()`, or an
entry has no `.ts` file.

## Project Structure

```
TrackType/
├── CMakeLists.txt        — Build system
├── resources.qrc         — Embedded icons and sounds (translations: CMakeLists.txt)
├── icons/                — SVG toolbar icons
├── sounds/               — Audio cues
├── translations/         — Qt Linguist .ts sources + runtime .ts parser
├── installer/            — Windows (WiX), Linux (.desktop, deb) packaging
├── main.cpp              — Entry point
├── mainwindow.h/cpp      — Floating toolbar UI
├── dictationcontroller.h/cpp — The dictation session (mic → speech recognition →
│                            typed text), with no GUI; driven by the toolbar/tray/hotkey
├── edgedock.h/cpp        — Lock-to-screen-edge and slide-away for the toolbar
├── launchonstartup.h, launchonstartup_<os> — Start at login (Run key / LaunchAgent /
│                            XDG autostart)
├── theme.h/cpp           — The colour palette and style-sheet colour tokens
├── textinjector.h/cpp    — Cross-platform Unicode text injector (types into the
│                            focused window); textinjector_<os> holds each backend
│                            (Win SendInput / macOS CGEvent / X11 XTest)
├── clipboardpaste.h/cpp  — Clipboard-paste mode: places the text, then restores the
│                            user's clipboard
├── macos_utils.h/.mm     — macOS window-behaviour helper
├── settingsdialog.h/cpp  — Configuration dialog
├── modelprovisioner.h/cpp — Finds the speech model file or downloads and verifies it
├── utterancesegmenter.h/cpp — Splits the audio stream into utterances; paces previews
├── appsettings.h/cpp     — AppSettings: every preference, its default, and its saved key
├── languages.h/cpp       — The UI and speech languages the settings offer
└── tests/                — Unit tests (ctest)
```

## License

See [LICENSE](LICENSE).
