#!/bin/bash
# Builds GLIS on this Mac and installs it for your user account.
# Double-click this file in Finder. The first time, macOS may ask you to approve it:
#   right-click it and choose Open, or on macOS 15 and later open System Settings > Privacy & Security
#   and click "Open Anyway". If that's awkward: in Terminal type "bash " then drag this file in and press Return.
# Nothing is downloaded except JUCE, the free toolkit GLIS is built with (only the first time).
#
# Updating: unzip the new GLIS folder and run this file again. The build is kept in
# ~/Library/Application Support/GLIS, so only what changed is rebuilt and JUCE isn't downloaded again.
set -e
cd "$(dirname "$0")"
SRC_DIR="$(pwd)"
WORK="$HOME/Library/Application Support/GLIS"

say_step() { printf "\n==> %s\n" "$1"; }
fail() { printf "\nGLIS could not be installed: %s\n\nPress Return to close." "$1"; read -r _; exit 1; }

say_step "Checking for Apple's developer tools"
if ! xcode-select -p >/dev/null 2>&1; then
  echo "Apple's free Command Line Tools are needed to build GLIS."
  echo "A window will ask you to install them. Click Install, wait for it to finish, then run this file again."
  xcode-select --install || true
  fail "the Command Line Tools aren't installed yet."
fi
command -v git >/dev/null 2>&1 || fail "git is missing. Run: xcode-select --install"

say_step "Checking for CMake"
CMAKE="$(command -v cmake || true)"
[[ -z "$CMAKE" && -x /Applications/CMake.app/Contents/bin/cmake ]] && CMAKE=/Applications/CMake.app/Contents/bin/cmake
[[ -z "$CMAKE" && -x /opt/homebrew/bin/cmake ]] && CMAKE=/opt/homebrew/bin/cmake
[[ -z "$CMAKE" && -x /usr/local/bin/cmake ]] && CMAKE=/usr/local/bin/cmake
if [[ -z "$CMAKE" ]]; then
  echo "CMake is needed to build GLIS. Download the macOS .dmg from https://cmake.org/download/,"
  echo "drag CMake into Applications, then run this file again."
  fail "CMake isn't installed yet."
fi
echo "Using $CMAKE"

JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
say_step "Copying this version of GLIS into ~/Library/Application Support/GLIS"
mkdir -p "$WORK/source"
# Only files whose contents changed are copied (and get a new timestamp), so the build only redoes what is new.
rsync -rlp --checksum --delete --exclude 'build-*' --exclude 'build' --exclude '.git' --exclude '.DS_Store' "$SRC_DIR/" "$WORK/source/" \
  || fail "couldn't copy the GLIS files."

if [[ -f "$WORK/build/CMakeCache.txt" ]]; then
  say_step "Building GLIS (only what changed; usually a few minutes)"
else
  say_step "Building GLIS (about 10 to 20 minutes the first time)"
fi
"$CMAKE" -S "$WORK/source" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release -DGLIS_BUILD_TESTS=OFF -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  || fail "the build setup failed (see the messages above)."
"$CMAKE" --build "$WORK/build" --config Release --parallel "$JOBS" || fail "the build failed (see the messages above)."

ART="$WORK/build/GLIS_artefacts/Release"
say_step "Installing"
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components" "$HOME/Applications"
rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/GLIS.vst3" "$HOME/Library/Audio/Plug-Ins/Components/GLIS.component" "$HOME/Applications/GLIS.app"
cp -R "$ART/VST3/GLIS.vst3"      "$HOME/Library/Audio/Plug-Ins/VST3/"
cp -R "$ART/AU/GLIS.component"   "$HOME/Library/Audio/Plug-Ins/Components/"
cp -R "$ART/Standalone/GLIS.app" "$HOME/Applications/"
for b in "$HOME/Library/Audio/Plug-Ins/VST3/GLIS.vst3" "$HOME/Library/Audio/Plug-Ins/Components/GLIS.component" "$HOME/Applications/GLIS.app"; do
  codesign --force --deep --sign - "$b" >/dev/null 2>&1 || true
done
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true

VERSION="$(sed -n 's/^project(GLIS VERSION \([0-9.]*\).*/\1/p' "$WORK/source/CMakeLists.txt")"
cat <<MSG

GLIS $VERSION is installed:
  VST3:        ~/Library/Audio/Plug-Ins/VST3/GLIS.vst3
  Audio Unit:  ~/Library/Audio/Plug-Ins/Components/GLIS.component
  App:         ~/Applications/GLIS.app

In Ableton Live: Settings > Plug-Ins > turn on "Use VST3 Plug-in System Folders", then click Rescan.
GLIS appears under Plug-Ins > VST3 > McEastlandAudio.
If Live was open while you updated, close it and open it again so it loads the new version.

Press Return to close.
MSG
read -r _
