# GLIS

**Bend time. Chop it. Spin it back.** A time-bend effect by McEastlandAudio, for Mac and Windows (VST3, Audio Unit and a stand-alone app).

![GLIS](docs/screenshots/GLIS.png)

GLIS records your track as it plays and bends it in time with your song: tape stops, spinbacks, half time, reverse, repeats, shuffles, scratches and glitches. Paint where they happen, or hold a pad to play one live.

## What's in it

- **One screen:** the SEQUENCER, the PADS, the MODES and eight big SOUND knobs.
- **SEQUENCER:** eleven rows of painted blocks over 1, 2, 4, 8 or 16 bars (the LENGTH buttons). Click or drag to paint, right-click to erase, drag a block's edge to make it longer. GRID snaps to 1/4, 1/8, 1/16 or 1/32. Click a row's colour bar to mute it. NEW rolls a few blocks for you and CLEAR empties the pattern.
  - **TIME:** STOP (a real tape stop, with START UP), SPINBACK, HALF, REVERSE, STRETCH and FREEZE.
  - **CHOP:** REPEAT, SHUFFLE, SCRATCH, GLITCH and CRUSH.
- **PADS:** the same eleven effects. Hold one to play it live: it lands on the beat (LANDS ON) and records into your DAW as automation. LATCH makes a tap hold. Every pad's dots open its settings card, and those settings shape its painted blocks too. GLITCH and SHUFFLE have dice and a LOCK. GLITCH keeps CLASSIC, JUMP, SWEEP UP and SWEEP DOWN, CHAOS, RANGE, RATE, ACCEL, SPREAD and FREQ JUMP.
- **REC:** arm it, play your song and hold the pads: what you play paints into the SEQUENCER as blocks, snapped to the GRID. It starts at the top of the pattern and records while the song plays. While it's on, the pads land on the GRID, so a block sits where you heard it. ADD keeps adding each time round; REPLACE clears a row the first time you press its pad. UNDO TAKE takes back the last pass. Right-click REC or UNDO TAKE to tie it to a button on your keyboard.
- **CATCH UP:** after every effect, your track drops back in time with the song.
- **MODES:** PURE, DUSTY, WARBLE, HAZE, SHRED, JET and GHOST set up a whole sound in one click, and four macro knobs play each one.
- **SOUND:** BEND, CHOP, TAPE, DIRT, SPACE, FILTER, LOW KEEP and MIX. They're GLIS's first eight controls, so a keyboard's first eight knobs (like a Komplete Kontrol S49) land on them.
- **DRAG OUT:** drops the last pattern into your DAW as a WAV.
- The McEastlandAudio family toolbar: 46 factory presets with blocks painted, your own presets, RANDOMISE with locks, snapshots A to D, undo and redo, and MIDI learn on every control and pad.
- Sets and presets made with GLIS 0.5 or older open with their lane, chop steps and pad rows turned into blocks.

## Install

Download the Mac .pkg or the Windows .exe from the [latest release](../../releases), then follow [INSTALL.md](INSTALL.md).

## Build it yourself

Needs CMake 3.22+, a C++20 compiler and JUCE 8.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_SOURCE_DIR=/path/to/JUCE
cmake --build build --config Release
```

`GlisDspTests` checks the sound engine, `GlisHostTest` loads the built VST3 the way a DAW does and plays audio through it (give it an older GLIS.vst3 and `Tests/fixtures/glis05-presets.txt` to check old sets open as blocks), and `GlisUiPreview` opens the window with a loop playing. The Mac and Windows installers are built by the GitHub Actions workflow (run it by hand, or push a `v*` tag).

## Licence

GLIS uses JUCE under its licence and the Inter typeface under the SIL Open Font Licence (see `Resources/fonts/OFL.txt`).
