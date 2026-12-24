# Dictation accuracy eval

`tst_dictationeval` measures how accurately TrackType turns speech into text. It
plays a folder of recorded clips through `WhisperSttEngine`, cut into small buffers
like the live microphone produces, so the engine's own voice detection decides where
each utterance starts and ends. It then compares the result with what was actually
said and reports the **word error rate (WER)**: the share of reference words that
were recognized wrong, missed, or added.

Use it to get a baseline before you change models, decoding settings or voice
detection, and to check that a change actually helped.

## 1. Record a clip set

The numbers only mean something for audio like your real use, so record it yourself
on the microphone and in the room you dictate in.

- **15–25 clips, 5–20 seconds each.** Speak at your normal dictation pace and volume.
- **Say what you actually dictate**: emails, chat messages, notes. Include the names,
  product terms and jargon you use, and some numbers and dates.
- **Include a few hard cases**: a sentence with a pause in the middle, a quiet
  start ("so…", "hi"), a long run-on sentence.
- **Add a few clips with no speech at all**, with an empty `.txt`: typing, a
  cough, a door, your phone buzzing, music in the background. Any text
  recognized there is made up (Whisper captions such sounds, e.g. typing as
  "(clapping)"; the engine filters those captions out), and these clips catch
  it if anything gets through.
- **Leave about half a second before you start speaking**, as you would after
  pressing the dictation hotkey. Don't trim the start tightly.
- **Leave out voice commands** ("new line", "period"). The eval scores the
  recognizer's text before command handling.

### With the recorder

`tracktype_record_clips` shows a prompt at a time, records it from the default
microphone just as the app would hear it, and writes the clip and its reference
text. [prompts.txt](prompts.txt) has 24 prompts that follow the list above. Copy
it and put in your own names, terms and kind of sentences first.

```sh
cmake -B build-eval -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-eval --config Release --target tracktype_record_clips
./build-eval/tests/tracktype_record_clips tests/eval/prompts.txt tests/eval/clips
```

On Windows it is `build-eval\tests\Release\tracktype_record_clips.exe`. On macOS
your terminal needs permission to use the microphone, and asks for it the first
time. Clips already in the folder are left alone, so you can stop and go on later;
to record one again, delete its `.wav` and `.txt`. If you said something else than
the prompt, correct the `.txt`.

You can also record with any other app, as described below.

### Reference text

Next to each `name.wav`, put a `name.txt` (UTF-8) with exactly what you said,
written the way you want it typed. For example, write "3 pm" if that is what you want
typed rather than "three p.m.". Capitalization and punctuation are ignored, so they
don't need to be exact.

### Audio format

Any **WAV** works: 8, 16 or 32-bit integer or 32-bit float, any sample rate, mono
or stereo. Clips are converted to the engine's 16 kHz mono 16-bit format by the
same converter `AudioCapture` uses, so 44.1 or 48 kHz recordings straight from a
recorder app are fine. Other files (24-bit WAV, m4a, mp3) are listed as skipped
and fail the run. Ways to get a WAV:

- **Audacity**: record, then *File → Export → Export as WAV*.
- **Convert an existing recording** with ffmpeg:
  ```sh
  ffmpeg -i recording.m4a -ar 16000 -ac 1 -c:a pcm_s16le clip-01.wav
  ```
- **Record directly with ffmpeg** on Windows (list devices first with
  `ffmpeg -list_devices true -f dshow -i dummy`):
  ```sh
  ffmpeg -f dshow -i audio="Microphone (Your Device)" -ar 16000 -ac 1 -c:a pcm_s16le clip-01.wav
  ```

### Where to keep them

The clips are recordings of your voice, so keep them out of git. `tests/eval/clips/`
is ignored for this purpose, but any folder works:

```
tests/eval/clips/
  01-email.wav      01-email.txt
  02-standup.wav    02-standup.txt
  03-silence.wav    03-silence.txt   (empty)
  ...
```

## 2. Build and run

Build the tests in **Release**: whisper in a Debug build is many times slower.

```sh
cmake -B build-eval -DBUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-eval --config Release --target tst_dictationeval
```

Run it with a model and the clip folder. On Windows, Qt's `bin` folder must be on
`PATH`.

```powershell
$env:TRACKTYPE_TEST_MODEL = "$env:LOCALAPPDATA\TrackType\TrackType\models\ggml-base.en.bin"
$env:TRACKTYPE_EVAL_DIR   = "tests\eval\clips"
$env:TRACKTYPE_EVAL_REPORT = "eval-base.en.tsv"
.\build-eval\tests\Release\tst_dictationeval.exe
```

```sh
TRACKTYPE_TEST_MODEL=~/.local/share/TrackType/TrackType/models/ggml-base.en.bin \
TRACKTYPE_EVAL_DIR=tests/eval/clips \
TRACKTYPE_EVAL_REPORT=eval-base.en.tsv \
./build-eval/tests/tst_dictationeval
```

| Variable | Meaning | Default |
|---|---|---|
| `TRACKTYPE_TEST_MODEL` | ggml model file to evaluate | required |
| `TRACKTYPE_EVAL_DIR` | folder of `name.wav` + `name.txt` pairs | required |
| `TRACKTYPE_EVAL_LANG` | whisper language code (`en`, `fr`, `auto`, …) | `en` |
| `TRACKTYPE_EVAL_VOCABULARY` | names and terms to expect, with commas between them, as in Settings | none |
| `TRACKTYPE_EVAL_CHUNK_MS` | size of each buffer fed to the engine | `20` |
| `TRACKTYPE_EVAL_TAIL_MS` | silence after each clip, i.e. how long you wait before stopping dictation | `500` |
| `TRACKTYPE_EVAL_REALTIME` | `1` feeds audio at wall-clock speed (see below) | `0` |
| `TRACKTYPE_EVAL_BEAM` | beam size for the final text, `1` = greedy | engine default |
| `TRACKTYPE_EVAL_CONTEXT` | `1` prompts each decode with the session's earlier text, `0` doesn't | engine default |
| `TRACKTYPE_EVAL_GATE` | drop utterances whose probability of speech, by the Silero voice model, is below this, e.g. `0.5`. The app has no such check: this shows whether it should | `0` (off) |
| `TRACKTYPE_EVAL_REPORT` | write per-clip results to this TSV file | none |
| `TRACKTYPE_EVAL_MAX_WER` | fail if overall WER is above this, e.g. `0.15` or `15%` | none |

## 3. Read the results

Each clip prints its WER, what was said (`ref`), what was recognized (`hyp`), and
for clips with errors a word-level diff:

```
[02-standup] WER 12.5%  (S 2, D 1, I 0 / 24 words)  audio 9.6 s  2 segment(s)  RTF 0.38  done 410 ms after stop
    ref:  Yesterday I finished the OptiTrack export and started on the calibration screen
    hyp:  I finished the opti track export. | And started on the calibration screen.
    diff: [-yesterday] i finished the [optitrack->opti] [+track] export ...
```

- **S, D, I** are substitutions (wrong word), deletions (missed word) and insertions
  (extra word). `[a->b]`, `[-a]` and `[+b]` mark them in the diff.
- **Segments** are the utterances the engine split the clip into, shown as ` | ` in
  `hyp`. Each segment is decoded on its own and typed as its own piece, so a sentence
  split at a pause often gets a stray period and capital letter. WER ignores
  punctuation and case, so check the segments for this.
- **First / last word lost** counts clips whose first or last word was dropped.
  A high first-word count means voice detection starts too late. A high last-word
  count means speech near the end is being lost.
- **Done … after stop** is the time from stopping dictation until the last text
  is out. The engine finalizes the utterance you were still speaking when you
  stopped, so this is roughly one decode, plus any backlog in realtime mode.
- **Overall WER** is total errors divided by total reference words, so long clips
  count for more than short ones.
- **RTF** (real-time factor) is processing time divided by audio length, when the
  engine is never behind. Live previews are spaced by twice their decode time
  (at least every 0.8 s of speech), and skipped while behind, so an RTF a little
  above 1.0 can still be usable. Whether a model really keeps up shows in realtime
  mode: watch **Done … after stop** (the lag you'd feel), and dropped audio, which
  only happens once the engine is 10 s behind.

### Modes

- **Lossless (default)**: audio is fed as fast as the engine can take it and none is
  dropped. The WER measures recognition accuracy only, and repeated runs give the
  same result.
- **Realtime** (`TRACKTYPE_EVAL_REALTIME=1`): audio arrives at the speed of real
  speech, so a model too slow for your machine drops audio as it would in the app.
  The dropped amount is reported. Use this when trying a bigger model.

## 4. Compare changes

Keep the clip set fixed. Save a report before a change (`eval-before.tsv`) and
another after it, then compare the `TOTAL` rows. On a set of a few hundred words,
a difference of one or two errors is noise. Even two runs of the same build can
differ by a word or two on long sessions, so repeat a run before trusting a small
change. Look for clear moves, and check the diffs to see whether the kind of error
changed.
