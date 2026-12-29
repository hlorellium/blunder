#!/bin/sh
# A native model viewer. No Blood build or microphone access.
set -eu
cd "$(dirname "$0")/.."
app="build/Model Studio.app"
mkdir -p build/studio "$app/Contents/MacOS"
python3 assets/compile.py build/studio/models.plist
clang -O2 -fobjc-arc -framework AppKit -framework SceneKit -framework QuartzCore \
    -framework Metal -framework MetalPerformanceShaders tools/model-studio.m -o "$app/Contents/MacOS/ModelStudio"
cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>ModelStudio</string>
<key>CFBundleName</key><string>Model Studio</string>
<key>CFBundleIdentifier</key><string>local.blunder.modelstudio</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
codesign --force --sign - "$app"
if [ "${1:-}" = "--build" ]; then exit 0; fi
exec "$app/Contents/MacOS/ModelStudio" "$@"
