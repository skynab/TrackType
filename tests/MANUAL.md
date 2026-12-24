# Checks by hand

CI has no graphics card, microphone or desktop, so these need a person and the real
thing. Go through them before a release, with the packages CI built. Run TrackType from a
terminal with more logging, and keep the log of anything that fails:

```sh
QT_LOGGING_RULES="tracktype.*.debug=true;tracktype.whisper.info=true" ./TrackType-Linux.AppImage
```

On Windows, set `QT_LOGGING_RULES` the same way and read the log with DebugView.

## Wayland: GNOME and KDE Plasma

Note the desktop's version and that of `xdg-desktop-portal`. Use a native Wayland app to
type into (GNOME Text Editor, Kate), not an XWayland one.

| Do | Expect |
|---|---|
| Set a hotkey in Settings | the desktop asks to confirm it; it then works with another app in front |
| Hold it, with push-to-talk on | dictation runs until the key is let go |
| Refuse the hotkey | TrackType says so, and still works by its button |
| Start dictating for the first time | the desktop asks to allow keyboard control; after allowing it, start again and the text is typed |
| Quit, start TrackType and dictate | it does not ask again |
| Refuse keyboard control | no crash or hang; it falls back to XTest, which reaches only X11 apps |
| End the session from the desktop's own indicator, then dictate | it asks again |
| Dictate accents (é, ñ), then Russian or Japanese | the right characters, or none on desktops that type only what the keyboard layout has; clipboard-paste mode types them all |
| *Undo Last Injection* | exactly the last text goes |

## GPU: Windows and Linux

The log's `using Vulkan0 backend` line (`tracktype.whisper`) names what decodes.

| On | Expect |
|---|---|
| NVIDIA, AMD and Intel graphics, one computer each | a GPU is used, and the text is right |
| A laptop with integrated and separate graphics | the separate one is used |
| A card with 4 GB or more | Settings offers the Large model; it loads, and the last text comes within about 2 s of stopping |
| Integrated graphics only | Settings does not offer the Large model |
| Windows without a graphics driver (a fresh virtual machine) | TrackType starts, logs `no Vulkan here: using the CPU`, and dictates |
| `GGML_DISABLE_VULKAN=1` | the CPU is used |

## Dictation accuracy

Record the clips once ([eval/README.md](eval/README.md)), then keep them: they are what
every change to recognition is measured with. Compare the default with
`TRACKTYPE_EVAL_GATE=0.5`, which leaves out sounds without a voice, and include a few
whispered and one-word clips, which that setting tends to lose.
