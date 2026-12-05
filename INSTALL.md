# Installing GLIS

GLIS is a time-bend effect by McEastlandAudio. Draw how fast your track plays, drop chops on the steps, and hold a move for a spinback, a brake or a stutter, all in time with your song. It's an audio effect. It works in Ableton Live and most other music apps (VST3), in Logic and GarageBand on Mac (Audio Unit), and as its own app.

This copy of GLIS isn't signed by Apple or Microsoft yet, so your computer will warn you once before it installs. The steps below get you past that.

## Mac (macOS 11 or later, Apple Silicon or Intel)

1. Double-click **GLIS-0.5.0-mac.pkg**. If you got a .zip, double-click it first to get the .pkg.
2. macOS says it can't check the file for malware. That's because it isn't signed yet. Click **Done** (or **OK**).
3. Open **System Settings > Privacy & Security**. Scroll down to the message about GLIS-0.5.0-mac.pkg and click **Open Anyway**. Enter your Mac password, then click **Open Anyway** again.
   - On macOS 14 (Sonoma) or older, you can instead right-click the .pkg, choose **Open**, then click **Open**.
4. Follow the installer. It installs:
   - **VST3:** for Ableton Live and most music apps
   - **Audio Unit:** for Logic and GarageBand
   - **GLIS app:** runs on its own, in Applications

The first time you open the GLIS app, macOS asks to use the microphone. Say **OK**, because the app bends whatever comes in through your audio input.

## Windows (10 or 11, 64-bit)

1. Double-click **GLIS-0.5.0-windows.exe**. If you got a .zip, right-click it, choose **Extract All**, then open the .exe inside.
   - Your web browser may warn about the download first. Choose **Keep** (in Edge, click **...** then **Keep**, then **Show more > Keep anyway**).
2. Windows shows **"Windows protected your PC"**. Click **More info**, then **Run anyway**.
3. Click **Yes** when Windows asks for permission, then follow the installer. The plugin goes to `C:\Program Files\Common Files\VST3`, the folder every music app checks.

## Turn it on in Ableton Live

1. Open Live's settings: **Live > Settings** on Mac, or **Options > Preferences** on Windows. Then go to **Plug-Ins**.
2. Turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
3. GLIS is in the Browser under **Plug-Ins > VST3 > McEastlandAudio**. It's an effect, so drag it onto an audio track, a return track, or your master.

In Logic or GarageBand, GLIS is under **Audio FX > Audio Units > McEastlandAudio**.

## Your first bend in Ableton

1. Put GLIS on a drum loop, a group or your master, and press play. A new GLIS opens in SIMPLE; click **FULL** for every control.
2. Open a preset like **Tape Stop Bar** or **Scratch Hands**. The teal line in the TIME LANE is the speed: drag it down to slow, stop or reverse, up for double speed. **LENGTH** at the top makes the lane 1, 2, 4, 8 or 16 bars.
3. Click the grey boxes under the lane to drop chops: **RPT** repeats, **GATE** cuts, **SKIP** jumps ahead, **GLCH** stutters.
4. Hold a pad in PERFORM, like **SPINBACK**. It starts on the beat so it lands in time. The box on each pad sets how long a tap plays.
5. Roll the dice on **GLITCH** for a new glitch, or press its **•••** to shape it.
6. In FULL, the buttons left of the lane pick what you draw: **FAST**, **SLOW**, **STOP** and **REV** each get their own line, and **PADS** lets you place the moves on the timeline.
7. Pick a MODE under the lane, like **DUSTY** or **JET**, and turn its four macro knobs. **OFF** goes back to your own settings.

## Play the pads from your keyboard in Live

GLIS is an audio effect, so in Live it only hears MIDI that a MIDI track sends to it:

1. Make a new MIDI track (**Create > Insert MIDI Track**). Leave it empty.
2. In that track's **MIDI From**, pick your keyboard (or **All Ins**).
3. In its **MIDI To**, pick the audio track GLIS is on. In the box under it, pick **GLIS**. (Can't see the In/Out boxes? Click the small **I/O** button at the right of the tracks.)
4. Arm the MIDI track (the record button), or set its **Monitor** to **In**.
5. Play **C, C#, D, D#, E and F** in any octave: SPINBACK, BRAKE, HALF, REPEAT, REVERSE and GLITCH. The light next to PERFORM flashes and shows each note GLIS hears.

In Live's piano roll, the pads sit at **C2 to F2** (notes 48 to 53, where middle C is C3), and the same six notes answer in every other octave too, so C1 to F1 and C3 to F3 work as well. Draw notes on that MIDI track to play the moves from a clip. A tap shorter than the QUANTISE step still plays one full step.

## Stay in time

- **CATCH UP** (under the lane, on in new GLIS windows and the factory presets): after a slow-down, a stop or a chop, your track drops back in time with the song on the next 1/16. Turn it off for the 0.2 feel, where a bend runs late until the pattern starts again.
- **GRID**: **1/4**, **1/8** or **1/16** makes every chop step that note length, and drawing on the lane snaps to it. A 6/8 or 7/8 song lines up on its own eighths. **AUTO** is the old way: 32 steps spread across the pattern.
- GLIS follows Live's bars, so a time signature change in your song starts the pattern on the new bar.
- Sets saved with GLIS 0.2 open on AUTO with CATCH UP off, so they play exactly as before.

## Drag the sound out

The wave tile in MASTER (FULL view) says **DRAG OUT**. Play your track through GLIS for at least one whole pattern, then drag that tile onto an audio track in Live (or into the Arrangement). It drops the last pattern you heard as a WAV, starting on its first beat, at your song's tempo. Stopped the song already? It still gives you the last pattern that had sound in it.

The files are kept in **Music > McEastlandAudio > GLIS Bounces**, so your Live Set still finds them later. Right-click the tile to open that folder.

## Play it from a controller

The eight knobs along the bottom, SPEED, SIZE, SCATTER, PITCH, TAPE, FILTER, CRUSH and ECHO, are GLIS's first eight controls, so the first eight knobs on most MIDI keyboards (like a Komplete Kontrol S49) land on them. Turning TAPE, FILTER, CRUSH or ECHO switches that effect on. To tie anything else to a knob, press **MIDI LEARN**, click the control (a lane point, chop step or pad too), then turn the knob. Click the GLIS logo at the top left for the version and these tips.

Sets made with GLIS 0.4 or older still play exactly the same, and open in FULL. Their GLITCH keeps its old sound (CLASSIC); new GLIS windows start on JUMP.

## Updating

Install the new version the same way. It replaces the old one. If your music app was open, quit and reopen it.

## Uninstalling

- **Mac:** delete `GLIS.vst3` from `/Library/Audio/Plug-Ins/VST3`, `GLIS.component` from `/Library/Audio/Plug-Ins/Components`, and `GLIS.app` from Applications.
- **Windows:** **Settings > Apps > Installed apps > GLIS > Uninstall**.

## Why the warnings?

Apple and Microsoft show these warnings for any app that isn't signed by a registered developer. Signing GLIS would remove them:

- **Mac:** an Apple Developer Program membership ($99 a year) gives a Developer ID. GLIS's installer builder then signs it and has Apple check it ("notarization"), so it opens with a normal double-click.
- **Windows:** a code-signing certificate, bought each year from a certificate authority. Signed installers get a much milder warning, and the warning goes away once enough people have installed that version.
