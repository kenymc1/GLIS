# Installing GLIS

GLIS is a time-bend effect by McEastlandAudio. Draw how fast your track plays, drop chops on the steps, and hold a move for a spinback, a brake or a stutter, all in time with your song. It's an audio effect. It works in Ableton Live and most other music apps (VST3), in Logic and GarageBand on Mac (Audio Unit), and as its own app.

This copy of GLIS isn't signed by Apple or Microsoft yet, so your computer will warn you once before it installs. The steps below get you past that.

## Mac (macOS 11 or later, Apple Silicon or Intel)

1. Double-click **GLIS-0.2.0-mac.pkg**. If you got a .zip, double-click it first to get the .pkg.
2. macOS says it can't check the file for malware. That's because it isn't signed yet. Click **Done** (or **OK**).
3. Open **System Settings > Privacy & Security**. Scroll down to the message about GLIS-0.2.0-mac.pkg and click **Open Anyway**. Enter your Mac password, then click **Open Anyway** again.
   - On macOS 14 (Sonoma) or older, you can instead right-click the .pkg, choose **Open**, then click **Open**.
4. Follow the installer. It installs:
   - **VST3:** for Ableton Live and most music apps
   - **Audio Unit:** for Logic and GarageBand
   - **GLIS app:** runs on its own, in Applications

The first time you open the GLIS app, macOS asks to use the microphone. Say **OK**, because the app bends whatever comes in through your audio input.

## Windows (10 or 11, 64-bit)

1. Double-click **GLIS-0.2.0-windows.exe**. If you got a .zip, right-click it, choose **Extract All**, then open the .exe inside.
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
2. Open a preset like **Tape Stop Bar** or **Scratch Hands**. The teal line in the TIME LANE is the speed: drag it down to slow, stop or reverse, up for double speed.
3. Click the grey boxes under the lane to drop chops: **RPT** repeats, **GATE** cuts, **SKIP** jumps ahead, **GLCH** stutters.
4. Hold a pad in MOVES, like **SPINBACK**. It starts on the next 1/16 so it lands in time, and lets go when you let go.
5. Want your keyboard to play the moves? Make a MIDI track, set its **MIDI To** to the track GLIS is on (pick GLIS in the second box), arm it, and play **C2 to F2**.

## Drag the sound out

The wave tile in MASTER says **DRAG OUT**. Play your track through GLIS for at least one whole pattern, then drag that tile onto an audio track in Live (or into the Arrangement). It drops the last pattern you heard as a WAV, starting on its first beat, at your song's tempo. Stopped the song already? It still gives you the last pattern that had sound in it.

The files are kept in **Music > McEastlandAudio > GLIS Bounces**, so your Live Set still finds them later. Right-click the tile to open that folder.

## Play it from a controller

The first eight knobs on most MIDI keyboards land on SPEED, SIZE, SMOOTH, SCATTER, PITCH, TAPE, FILTER and MIX. Press **MIDI** at the top, click any control (a lane point or chop step too), then turn a knob to tie them together. Click the GLIS logo at the top left for the version and these tips.

## Updating

Install the new version the same way. It replaces the old one. If your music app was open, quit and reopen it.

## Uninstalling

- **Mac:** delete `GLIS.vst3` from `/Library/Audio/Plug-Ins/VST3`, `GLIS.component` from `/Library/Audio/Plug-Ins/Components`, and `GLIS.app` from Applications.
- **Windows:** **Settings > Apps > Installed apps > GLIS > Uninstall**.

## Why the warnings?

Apple and Microsoft show these warnings for any app that isn't signed by a registered developer. Signing GLIS would remove them:

- **Mac:** an Apple Developer Program membership ($99 a year) gives a Developer ID. GLIS's installer builder then signs it and has Apple check it ("notarization"), so it opens with a normal double-click.
- **Windows:** a code-signing certificate, bought each year from a certificate authority. Signed installers get a much milder warning, and the warning goes away once enough people have installed that version.
