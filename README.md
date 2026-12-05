# GLIS

**Bend time. Chop it. Spin it back.** A time-bend effect by McEastlandAudio, for Mac and Windows (VST3, Audio Unit and a stand-alone app).

![GLIS](docs/screenshots/GLIS-simple.png)

GLIS records your track as it plays and reads it back at whatever speed you draw, so it can slow down, stop, reverse, repeat and stutter while it stays locked to your song's tempo. Every pattern it snaps back to "now", so you never drift off the beat.

## What's in it

- **SIMPLE and FULL:** new GLIS windows open in SIMPLE: the lane, the steps, the MODES, the six pads and five big knobs (BEND, CHOP, TAPE, DIRT, SPACE), each moving several controls at once. FULL, one click away, shows everything. Sets saved with an older GLIS open in FULL.
- **TIME LANE:** set the speed across 1, 2, 4, 8 or 16 bars (the LENGTH buttons at the top), from double speed down through half, a full stop and reverse, with nodes like automation in your DAW. Click to add a node, drag to move it, double-click or right-click to delete it. Nodes snap to the GRID; hold Shift to place one freely. Drag the dot between two nodes to bend the line.
- **EDIT LANE:** the buttons on the left of the lane pick what you're drawing: ALL (the main speed line), FAST, SLOW, STOP or REV (each its own automation line that stacks on top), CHOPS, or PADS (a row per pad, so the moves play from the timeline). DRAG MIDI drops the pad rows onto a MIDI track as notes.
- **COLOUR CODED:** the lane is shaded by what it does (amber faster, blue slower, red stopped, purple reverse), every chop type and pad has its own colour, and a legend sits under the lane.
- **SHAPES:** 24 ready-made speed curves in five groups: stops, speed changes, reverses, rhythms and drifts.
- **CHOP STEPS:** up to 64 steps under the lane. RPT repeats a step, GATE cuts it, SKIP races through it, GLCH turns it into a burst of tiny grains.
- **GRID and CATCH UP:** make each step a 1/4, 1/8 or 1/16 note (odd meters line up too), and drop back in time with the song after every bend or chop.
- **MODES:** PURE, DUSTY, WARBLE, HAZE, SHRED, JET and GHOST set up a whole sound in one click, and four macro knobs play each one. In both views.
- **PERFORM:** six pads, SPINBACK, BRAKE, HALF, REPEAT, REVERSE and GLITCH, on the screen or on C to F in any octave. Each pad has its own HOLD, how long one tap plays (1/32 up to 2 bars, or AUTO). QUANTISE starts them on the beat and LATCH makes a tap hold.
- **GLITCH CARD:** the dice on the GLITCH pad rolls a new glitch; the ••• opens its card with CLASSIC, JUMP, SWEEP UP and SWEEP DOWN, CHAOS, RANGE, RATE, ACCEL, SPREAD, a LOCK, and a frequency range from 20 Hz to 20 kHz it jumps across.
- **GRAINS:** SIZE, SMOOTH, SCATTER, PITCH, REGRAB (feedback) and WIDTH. SPEED BENDS PITCH picks TAPE (slower is lower) or KEEP KEY (stays in key).
- **COLOUR:** TAPE wow and warmth, CRUSH, a FILTER that closes as the speed drops, and synced ECHO, all on the warped sound only.
- **MASTER:** LOW KEEP keeps your kick and bass dry, DUCK drops the dry track during a move, TONE tilts the warped sound, MIX blends it in, and DRAG OUT drops the last pattern into your DAW as a WAV.
- **FX ROW:** eight knobs along the bottom, the same in both views: SPEED, SIZE, SCATTER, PITCH, TAPE, FILTER, CRUSH and ECHO. They're GLIS's first eight controls, so a keyboard's first eight knobs (like a Komplete Kontrol S49) land on them.
- The McEastlandAudio family toolbar: 103 factory presets in 15 groups, your own presets, RANDOMISE with locks, snapshots A to D, undo and redo, and MIDI learn on every control, chop step and pad.

![GLIS FULL view](docs/screenshots/GLIS-full.png)

## Install

Download the Mac .pkg or the Windows .exe from the [latest release](../../releases), then follow [INSTALL.md](INSTALL.md).

## Build it yourself

Needs CMake 3.22+, a C++20 compiler and JUCE 8.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_SOURCE_DIR=/path/to/JUCE
cmake --build build --config Release
```

`GlisDspTests` checks the sound engine, `GlisHostTest` loads the built VST3 the way a DAW does and plays audio through it, and `GlisUiPreview` opens the window with a loop playing. The Mac and Windows installers are built by the GitHub Actions workflow (run it by hand, or push a `v*` tag).

## Licence

GLIS uses JUCE under its licence and the Inter typeface under the SIL Open Font Licence (see `Resources/fonts/OFL.txt`).
