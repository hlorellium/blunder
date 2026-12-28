#!/bin/sh
# Builds build/Blunder-<version>.dmg: the app, and a shortcut to Applications to drag it onto.
set -eu
cd "$(dirname "$0")"
./make-app.sh
version=$(plutil -extract CFBundleShortVersionString raw native/Info.plist)
dmg="build/Blunder-$version.dmg"
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
ditto build/Blunder.app "$folder/Blunder.app"
ln -s /Applications "$folder/Applications"
hdiutil create -quiet -volname Blunder -srcfolder "$folder" -fs HFS+ -format UDZO -ov "$dmg"
hdiutil verify -quiet "$dmg"
echo "Built $dmg"
