#!/bin/sh
# Builds build/Blunder.app. The microphone prompt only works from an app bundle.
set -eu
cd "$(dirname "$0")"
PATH="$HOME/.blood/bin:$PATH"
app=build/Blunder.app
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
tools/package.sh build --release -o "$PWD/$app/Contents/MacOS/blunder"
cp native/Info.plist "$app/Contents/Info.plist"
rm -rf "$app/Contents/Resources/nmp.mlpackage" "$app/Contents/Resources/nmp.mlmodelc"
if xcrun --find coremlcompiler >/dev/null 2>&1; then
    xcrun coremlcompiler compile models/nmp.mlpackage "$app/Contents/Resources/"
else
    cp -R models/nmp.mlpackage "$app/Contents/Resources/"
fi
python3 assets/compile.py "$app/Contents/Resources/models.plist"
cp native/scene.metal native/hand.bin native/*.png "$app/Contents/Resources/"
rm -rf "$app/Contents/Resources/hand-license.txt" "$app/Contents/Resources/licenses"
mkdir -p "$app/Contents/Resources/licenses"
cp THIRD_PARTY.md licenses/* "$app/Contents/Resources/licenses/"
cp hand/LICENSE.md "$app/Contents/Resources/licenses/hand.txt"
cp models/LICENSE.txt "$app/Contents/Resources/licenses/basic-pitch.txt"
cp models/NOTICE.txt "$app/Contents/Resources/licenses/basic-pitch-notice.txt"
codesign --force --sign - "$app"
echo "Built $app"
