#!/usr/bin/env bash
# Builds GLIS-<version>-mac.pkg from a finished Release build.
# Usage: installer/mac/build_pkg.sh <build-dir> <version>
# Optional environment (leave unset for an unsigned test installer):
#   GLIS_APP_SIGN_ID        "Developer ID Application: <Name> (<TEAMID>)"
#   GLIS_INSTALLER_SIGN_ID  "Developer ID Installer: <Name> (<TEAMID>)"
#   GLIS_NOTARY_PROFILE     keychain profile made with `xcrun notarytool store-credentials`
set -euo pipefail

BUILD_DIR="${1:?build dir}"
VERSION="${2:?version}"
ART="$BUILD_DIR/GLIS_artefacts/Release"
OUT="$BUILD_DIR/installer"
STAGE="$OUT/stage"
ID="com.mceastlandaudio.glis"

rm -rf "$OUT"; mkdir -p "$STAGE/vst3" "$STAGE/au" "$STAGE/app" "$OUT/pkgs"

cp -R "$ART/VST3/GLIS.vst3"       "$STAGE/vst3/"
cp -R "$ART/AU/GLIS.component"    "$STAGE/au/"
cp -R "$ART/Standalone/GLIS.app"  "$STAGE/app/"

if [[ -n "${GLIS_APP_SIGN_ID:-}" ]]; then
  for b in "$STAGE/vst3/GLIS.vst3" "$STAGE/au/GLIS.component" "$STAGE/app/GLIS.app"; do
    codesign --force --deep --timestamp --options runtime --sign "$GLIS_APP_SIGN_ID" "$b"
    codesign --verify --deep --strict "$b"
  done
else
  # No Developer ID: sign "ad hoc" so Apple Silicon Macs will load the plugin (macOS still asks the user to approve the installer once).
  for b in "$STAGE/vst3/GLIS.vst3" "$STAGE/au/GLIS.component" "$STAGE/app/GLIS.app"; do
    codesign --force --deep --sign - "$b"
  done
fi

pkgbuild --root "$STAGE/vst3" --identifier "$ID.vst3" --version "$VERSION" \
         --install-location "/Library/Audio/Plug-Ins/VST3" "$OUT/pkgs/GLIS-VST3.pkg"
pkgbuild --root "$STAGE/au" --identifier "$ID.au" --version "$VERSION" \
         --install-location "/Library/Audio/Plug-Ins/Components" "$OUT/pkgs/GLIS-AU.pkg"
pkgbuild --root "$STAGE/app" --identifier "$ID.app" --version "$VERSION" \
         --install-location "/Applications" "$OUT/pkgs/GLIS-App.pkg"

cat > "$OUT/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>GLIS ${VERSION}</title>
  <organization>com.mceastlandaudio</organization>
  <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <os-version min="11.0"/>
  <choices-outline>
    <line choice="vst3"/>
    <line choice="au"/>
    <line choice="app"/>
  </choices-outline>
  <choice id="vst3" title="GLIS VST3 (Ableton Live and most DAWs)"><pkg-ref id="$ID.vst3"/></choice>
  <choice id="au"   title="GLIS Audio Unit (Logic, GarageBand)"><pkg-ref id="$ID.au"/></choice>
  <choice id="app"  title="GLIS Standalone app"><pkg-ref id="$ID.app"/></choice>
  <pkg-ref id="$ID.vst3" version="$VERSION">GLIS-VST3.pkg</pkg-ref>
  <pkg-ref id="$ID.au"   version="$VERSION">GLIS-AU.pkg</pkg-ref>
  <pkg-ref id="$ID.app"  version="$VERSION">GLIS-App.pkg</pkg-ref>
</installer-gui-script>
XML

PKG="$OUT/GLIS-${VERSION}-mac.pkg"
SIGN_ARGS=()
[[ -n "${GLIS_INSTALLER_SIGN_ID:-}" ]] && SIGN_ARGS=(--sign "$GLIS_INSTALLER_SIGN_ID")
productbuild --distribution "$OUT/distribution.xml" --package-path "$OUT/pkgs" ${SIGN_ARGS[@]+"${SIGN_ARGS[@]}"} "$PKG"

if [[ -n "${GLIS_NOTARY_PROFILE:-}" && -n "${GLIS_INSTALLER_SIGN_ID:-}" ]]; then
  xcrun notarytool submit "$PKG" --keychain-profile "$GLIS_NOTARY_PROFILE" --wait
  xcrun stapler staple "$PKG"
fi

echo "Built $PKG"
