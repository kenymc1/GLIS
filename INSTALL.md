# Installing GLIS

GLIS is a time-bend effect by McEastlandAudio. Paint tape stops, spinbacks, repeats and glitches onto a pattern, or hold a pad to play one live, all in time with your song. It's an audio effect. It works in Ableton Live and most other music apps (VST3), in Logic and GarageBand on Mac (Audio Unit), and as its own app.

This copy of GLIS isn't signed by Apple or Microsoft yet, so your computer will warn you once before it installs. The steps below get you past that.

## Mac (macOS 11 or later, Apple Silicon or Intel)

1. Double-click **GLIS-0.7.0-mac.pkg**. If you got a .zip, double-click it first to get the .pkg.
2. macOS says it can't check the file for malware. That's because it isn't signed yet. Click **Done** (or **OK**).
3. Open **System Settings > Privacy & Security**. Scroll down to the message about GLIS-0.7.0-mac.pkg and click **Open Anyway**. Enter your Mac password, then click **Open Anyway** again.
   - On macOS 14 (Sonoma) or older, you can instead right-click the .pkg, choose **Open**, then click **Open**.
4. Follow the installer. It installs:
   - **VST3:** for Ableton Live and most music apps
   - **Audio Unit:** for Logic and GarageBand
   - **GLIS app:** runs on its own, in Applications

The first time you open the GLIS app, macOS asks to use the microphone. Say **OK**, because the app bends whatever comes in through your audio input.

## Windows (10 or 11, 64-bit)

1. Double-click **GLIS-0.7.0-windows.exe**. If you got a .zip, right-click it, choose **Extract All**, then open the .exe inside.
   - Your web browser may warn about the download first. Choose **Keep** (in Edge, click **...** then **Keep**, then **Show more > Keep anyway**).
2. Windows shows **"Windows protected your PC"**. Click **More info**, then **Run anyway**.
3. Click **Yes** when Windows asks for permission, then follow the installer. The plugin goes to `C:\Program Files\Common Files\VST3`, the folder every music app checks.

## Turn it on in Ableton Live

1. Open Live's settings: **Live > Settings** on Mac, or **Options > Preferences** on Windows. Then go to **Plug-Ins**.
2. Turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
3. GLIS is in the Browser under **Plug-Ins > VST3 > McEastlandAudio**. It's an effect, so drag it onto an audio track, a return track, or your master.

In Logic or GarageBand, GLIS is under **Audio FX > Audio Units > McEastlandAudio**.

## Your first bend in Ableton

1. Put GLIS on a drum loop, a group or your master, and press play.
2. Open a preset like **Tape Stop End** or **Shuffle Beat**. The coloured blocks in the SEQUENCER are where each effect plays, every time the pattern comes round. **LENGTH** at the top makes the pattern 1, 2, 4, 8 or 16 bars.
3. Click or drag on a row to paint a block. Right-click to erase, and drag a block's edge to make it longer. **GRID** sets what it snaps to. Click a row's colour bar to mute that row.
4. Hold a pad, like **SPINBACK**. It starts on the beat (**LANDS ON**) so it lands in time. **LATCH** makes a tap hold until you tap again.
5. Press a pad's **•••** to open its settings. They shape the pad and every block of that effect. Roll the dice on **GLITCH** or **SHUFFLE** for a new one, and press **LOCK** to keep it.
6. Pick a MODE, like **DUSTY** or **JET**, and turn its four macro knobs. **OFF** goes back to your own settings.
7. Turn the eight SOUND knobs. **MIX** brings your dry track back in.

## Record the pads into Live

Each pad is a control Live can record. Turn on **Automation Arm** in Live's Arrangement (you don't need to arm the track), press record, and play the pads on the screen or from a controller. The presses land as automation you can edit later.

## Stay in time

- **CATCH UP** (next to the GRID, on in new GLIS windows): after an effect, your track drops back in time with the song on the next 1/16. Turn it off and a slow-down runs late until the pattern starts again.
- GLIS follows Live's bars, so a time signature change in your song starts the pattern on the new bar.

## Drag the sound out

The tile at the bottom right says **DRAG OUT**. Play your track through GLIS for at least one whole pattern, then drag that tile onto an audio track in Live (or into the Arrangement). It drops the last pattern you heard as a WAV, starting on its first beat, at your song's tempo. Stopped the song already? It still gives you the last pattern that had sound in it.

The files are kept in **Music > McEastlandAudio > GLIS Bounces**, so your Live Set still finds them later. Right-click the tile to open that folder.

## Play it from a controller

The eight SOUND knobs, BEND, CHOP, TAPE, DIRT, SPACE, FILTER, LOW KEEP and MIX, are GLIS's first eight controls, so the first eight knobs on most MIDI keyboards (like a Komplete Kontrol S49) land on them. The numbers 1 to 8 under them show which knob is which. To tie anything else to a knob or a pad to a button, press **MIDI**, click the control (or right-click a pad), then move the knob or press the button. Click the GLIS logo at the top left for the version and these tips.

## Sets made with an older GLIS

Sets and presets made with GLIS 0.5 or older open with their time lane, chop steps and pad rows turned into blocks: slow stretches become HALF, stops become STOP, backwards becomes REVERSE, and RPT, SKIP and GLCH steps become REPEAT, SHUFFLE and GLITCH. Most sound the same, but a few lanes with steep curves may sound a little different, because the blocks play whole effects. GLIS 0.6 no longer plays pads from MIDI notes, so a MIDI clip that played the old pads does nothing now. Record the pads as automation instead.

## Updating

Install the new version the same way. It replaces the old one. If your music app was open, quit and reopen it.

## Uninstalling

- **Mac:** delete `GLIS.vst3` from `/Library/Audio/Plug-Ins/VST3`, `GLIS.component` from `/Library/Audio/Plug-Ins/Components`, and `GLIS.app` from Applications.
- **Windows:** **Settings > Apps > Installed apps > GLIS > Uninstall**.

## Why the warnings?

Apple and Microsoft show these warnings for any app that isn't signed by a registered developer. Signing GLIS would remove them:

- **Mac:** an Apple Developer Program membership ($99 a year) gives a Developer ID. GLIS's installer builder then signs it and has Apple check it ("notarization"), so it opens with a normal double-click.
- **Windows:** a code-signing certificate, bought each year from a certificate authority. Signed installers get a much milder warning, and the warning goes away once enough people have installed that version.
