# GLIS

**Bend time. Chop it. Spin it back.** A time-bend effect by McEastlandAudio, for Mac and Windows (VST3, Audio Unit and a stand-alone app).

![GLIS](docs/screenshots/GLIS-main.png)

GLIS records your track as it plays and reads it back at whatever speed you draw, so it can slow down, stop, reverse, repeat and stutter while it stays locked to your song's tempo. Every pattern it snaps back to "now", so you never drift off the beat.

## What's in it

- **TIME LANE:** set the speed across 1, 2 or 4 bars, from double speed down through half, a full stop and reverse, with nodes like automation in your DAW. Click to add a node, drag to move it, double-click or right-click to delete it. Nodes snap to the GRID (1/4, 1/8 or 1/16); hold Shift to place one freely. Drag the dot between two nodes to bend the line. DRAW, LINE and CURVE still work and turn into nodes you can move. STEP jumps from node to node, GLIDE slides.
- **COLOUR CODED:** the lane is shaded by what it does (amber faster, blue slower, red stopped, purple reverse), every chop type has its own colour, and each MOVE pad shows its colour on the lane while it plays. A legend sits under the lane.
- **SHAPES:** 24 ready-made speed curves for the lane, in five groups: stops, speed changes, reverses, rhythms and drifts.
- **CHOP STEPS:** 32 steps under the lane. RPT repeats a step, GATE cuts it, SKIP races through it, GLCH turns it into a burst of tiny grains.
- **GRID and CATCH UP:** make each step a 1/4, 1/8 or 1/16 note (odd meters line up too), and drop back in time with the song after every bend or chop.
- **MODES:** PURE, DUSTY, WARBLE, HAZE, SHRED, JET and GHOST set up a whole sound in one click, and four macro knobs play each one.
- **GRAINS:** SIZE, SMOOTH, SCATTER, PITCH, REGRAB (feedback) and WIDTH shape how the audio is cut up and glued back. SPEED BENDS PITCH picks TAPE (slower is lower, like a record) or KEEP KEY (stays in key, and a stop freezes the sound).
- **MOVES:** six hold pads, SPINBACK, BRAKE, HALF, REPEAT, REVERSE and GLITCH, on the screen or on C to F in any octave (C2 to F2 in Live). QUANTISE starts them on the next 1/16, 1/8 or 1/4, and LATCH makes a tap hold.
- **COLOUR:** TAPE wow and warmth, CRUSH, a FILTER that closes as the speed drops, and synced ECHO, all on the warped sound only.
- **MASTER:** LOW KEEP keeps your kick and bass dry under the bends, DUCK drops the dry track during a move, TONE tilts the warped sound, and MIX blends it in.
- **DRAG OUT:** drag the wave tile in MASTER into your DAW to drop the last pattern GLIS played as a WAV, cut to the pattern and starting on the beat.
- The McEastlandAudio family toolbar: 103 factory presets in 15 groups, your own presets, RANDOMISE with locks, snapshots A to D, undo and redo, MIDI learn on every control and chop step, and a CONTROLLER bank so a keyboard's first eight knobs just work.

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
