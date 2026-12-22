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
| All | Qt 6.2+ with LinguistTools (for the translations), CMake 3.16+, C++17 compiler |
| Windows | MSVC 2019+ or MinGW-w64 |
| macOS | Xcode 13+; grant **Accessibility** permission so TrackType can type into other apps (and **Microphone** permission for dictation) |
| Linux | `libx11-dev` + `libxtst-dev` (Debian/Ubuntu) or `libX11-devel` + `libXtst-devel` (Fedora/RHEL); X11/XWayland required |

### Text injection & permissions

Recognized speech is typed into whatever window currently has focus
(`TextInjector`). Backends and their requirements:

| Platform | How text is injected | Requirement / limitation |
|---|---|---|
| Windows | `SendInput` with `KEYEVENTF_UNICODE` — layout-independent Unicode | none |
| macOS | `CGEventKeyboardSetUnicodeString` + `CGEventPost` | **Accessibility permission is required** (System Settings → Privacy & Security → Accessibility). Without it macOS drops the keystrokes, so TrackType does not start dictating and says why. |
| Linux (X11 / XWayland) | XTest: the keyboard's own keys where it has the character, spare keycodes remapped for the rest (full Unicode) | works for X11 apps and XWayland clients |
| Linux (no X display) | uinput fallback (ASCII only), used only when no X display is available — Wayland blocks synthetic XTest input to native clients | needs **write access to `/dev/uinput`**, which most distributions give only to root, and TrackType does not set it up. Without it TrackType does not start dictating and says why. With it, use **clipboard-paste** mode for full Unicode. |

**Clipboard-paste mode** (Settings → *Type text by: Clipboard paste*) puts each
result on the clipboard and synthesizes Ctrl/Cmd+V. Use it where per-character
injection is unreliable (no X display, some Electron/Java apps). The Ctrl+V goes
through the same backend as typing, so with no X display it also needs
`/dev/uinput` access. The previous clipboard contents are restored shortly after
each paste.

**Global hotkey** (Settings → *Dictation hotkey*) toggles dictation from any app
via a system-wide shortcut, with an optional push-to-talk (hold) mode. It uses
`RegisterHotKey` (Windows), Carbon `RegisterEventHotKey` (macOS), and `XGrabKey`
(Linux, X11/XWayland — pure Wayland has no global-hotkey API). On Windows,
`RegisterHotKey` reports only the press, so TrackType watches the key until it
is let go. If the system refuses the hotkey (another app already uses it, or the
key cannot be registered), TrackType says so: at once when you pick it in
Settings, or with a tray notification at launch.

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

The UI translations are the `.ts` files in `translations/`. CMake compiles each
to a `.qm` file with `lrelease` and embeds it in the binary, so building needs
Qt's LinguistTools (Homebrew `qttools`; Debian/Ubuntu `qt6-tools-dev` and
`qt6-l10n-tools`).

To try a translation without rebuilding, compile it (`lrelease
tracktype_<code>.ts`) and put the resulting `tracktype_<code>.qm` in the
user-data folder below; it takes precedence over the built-in one the next
time that language is selected.

| Platform | Path |
|---|---|
| macOS | `~/Library/Application Support/TrackType/translations/` |
| Windows | `%LOCALAPPDATA%\TrackType\TrackType\translations\` |
| Linux | `~/.local/share/TrackType/translations/` |

### Adding a new language

1. Create `translations/tracktype_<code>.ts` following the format of an existing file.
   CMake picks it up, compiles it and embeds it in the binary.
2. Add the code and the language's own name for itself to `Languages::ui()` in
   `src/core/languages.cpp`; that list fills the language picker in Settings.

`tst_languages` fails if a `.ts` file has no entry in `Languages::ui()`, or an
entry has no `.ts` file.

### After adding or changing a text

Bring the `.ts` files up to date with the source, then translate the new entries
(Qt Linguist, or any editor):

```bash
cmake --build build --target update_translations
```

`tst_translations` fails if a text is missing from a `.ts` file or has no
translation there. One marked `type="unfinished"` passes, and the app shows it:
the mark means that someone who speaks the language should still review it.
Texts no longer in the source are kept, marked `type="vanished"`, and left out
of the app.

## Project Structure

```
TrackType/
├── CMakeLists.txt        — Build system (one static library per src/ area, plus the app;
│                            fetches whisper.cpp v1.9.1)
├── resources.qrc         — Embedded icons, sounds and style sheets (translations: CMakeLists.txt)
├── icons/                — SVG toolbar icons
├── sounds/               — Audio cues
├── styles/               — Qt style sheets, one per surface; colours as Theme tokens (theme.h)
├── translations/         — Qt Linguist .ts sources (compiled and embedded by CMake)
├── installer/            — Windows (WiX), Linux (.desktop, deb) packaging
├── tests/                — Unit tests (ctest)
└── src/
    ├── main.cpp          — Entry point
    ├── core/             — The dictation pipeline, on Qt Core only, unit-tested
    │                       headless (tracktype_core)
    │   ├── dictationcontroller — The dictation session (mic → speech recognition →
    │   │                         typed text), with no GUI; driven by the toolbar/tray/hotkey
    │   ├── typedtext           — What was typed and can be taken back: the live
    │   │                         partial and the last text, for undo
    │   ├── utterancesegmenter  — Splits the audio stream into utterances; paces previews
    │   ├── recognitionsession  — What is decoded and how (language, beam, prompt), over
    │   │                         any SpeechDecoder; unit-tested with a fake one
    │   ├── threadedsttengine   — Runs a recognition session on its own thread: model
    │   │                         loads, backlog, stopping; unit-tested with a fake decoder
    │   ├── languages           — The UI and speech languages the settings offer
    │   └── …                   — speech detection, PCM conversion, transcript processing
    ├── settings/         — AppSettings: every preference, its default, the rules
    │                       that tie them together and its saved key; the window
    │                       position (WindowState) (tracktype_settings)
    ├── app/              — AppController: the settings (loaded, applied, saved),
    │                       the app's one status, and what the controls do, with no
    │                       GUI (tracktype_app); StatusDisplay: how the status shows;
    │                       SystemIntegration: the hotkey, launch at login and UI
    │                       language kept in step with the settings;
    │                       Application: builds the real parts and the window
    ├── theme/            — Theme: the colour palette and style-sheet colour tokens
    │                       (tracktype_theme, Qt Core only)
    ├── audio/            — Microphone capture on its own thread (AudioCapture)
    ├── stt/              — whisper.cpp speech recognition: WhisperDecoder (the whisper
    │                       calls), WhisperSttEngine (a ThreadedSttEngine that loads it)
    ├── models/           — ModelCatalog: the models on offer, with those the user
    │                       added; ModelProvisioner: finds the speech model or
    │                       downloads and verifies it
    ├── inject/           — Typing into the focused window: TextInjector and
    │                       clipboard-paste mode (ClipboardPaste), over one
    │                       KeyboardOutput per OS in textinjector_<os> (Win SendInput /
    │                       macOS CGEvent / X11 XTest, planned by X11Typing)
    ├── platform/         — Global hotkey and start-at-login, one file per OS
    │                       (<name>_win/_mac/_linux); what the windows need of the OS
    └── ui/               — The floating toolbar (MainWindow) and its tray menu, the
                            model's download and failure dialogs (ModelDialogs),
                            Settings dialog and its voice-commands table, edge dock,
                            preview, UI translations (tracktype_ui, tested offscreen)
```

## License

See [LICENSE](LICENSE).
