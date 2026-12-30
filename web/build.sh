#!/bin/sh
# Builds Blunder for the browser into build/web. Needs Blood 0.0.25, and `brew install llvm lld` for the WebAssembly side.
#   sh web/build.sh          then: python3 web/serve.py
#   sh web/build.sh check    only typecheck
# Blood wants the app and the page's package side by side in a workspace, so they are copied to build/web-stage first.
set -eu
cd "$(dirname "$0")/.."
blood=${BLOOD:-$(command -v blood || echo "$HOME/.blood/bin/blood")}
brew=${HOMEBREW_PREFIX:-/opt/homebrew}
export BLOOD_CC="${BLOOD_CC:-$brew/opt/llvm/bin/clang}" BLUNDER_LLVM="$brew/opt/llvm/bin" BLUNDER_WASM_LD="$brew/opt/lld/bin/wasm-ld"
export BLOOD_WASM_LD="$PWD/web/link.py"
stage=build/web-stage; out=build/web
mkdir -p "$stage/app" "$stage/web" "$out"
rsync -a --delete --include='*.blood' --exclude='*' ./ "$stage/app/"
rsync -a --delete --include='*.blood' --exclude='*' web/ "$stage/web/"
printf 'Workspace { members: ["app", "web"] }\n' > "$stage/workspace.blood"
[ ! -f web/package.lock ] || cp web/package.lock "$stage/package.lock"
if [ "${1:-}" = check ]; then cd "$stage" && exec "$blood" check web; fi
(cd "$stage" && "$blood" build web --release --opt 3 --lto full --emit cdylib --target wasm32-unknown-unknown -o surface.wasm)
[ -f web/package.lock ] || [ ! -f "$stage/package.lock" ] || cp "$stage/package.lock" web/package.lock
# The guitar, the hand and the look, from the Mac's own (needs `brew install glslang spirv-cross webp` too).
models=build/models/web
mkdir -p "$models"
if [ ! -f "$models/catalog.json" ] || [ -n "$(find native room/stations.h assets tools/export-models.m -newer "$models/catalog.json" -type f ! -name '*.png' | head -1)" ]; then
    python3 assets/compile.py build/models/models.plist
    clang -O2 -fobjc-arc -framework AppKit -framework SceneKit -framework Metal -framework QuartzCore -framework MetalPerformanceShaders tools/export-models.m -o build/models/export
    build/models/export build/models/models.plist "$models"
fi
rsync -a --delete --exclude='*.png' --exclude='*.webp' --exclude='*.wasm' --exclude=scene.js --exclude=hand.bin --exclude=models --exclude=vendor --exclude=fonts web/js/ "$out/"
rsync -a --delete --exclude='*.png' "$models/" "$out/models/"
sh web/hand/build.sh "$out/hand.wasm"
python3 web/shader.py native/scene.metal "$out/scene.js"
cp native/hand.bin "$out/"
rsync -a --delete web/vendor/ "$out/vendor/"
rsync -a --delete web/fonts/ "$out/fonts/"
cp "$stage/surface.wasm" "$out/"
# Lossless WebP keeps every RGB pixel bit-identical while cutting room image transfer by ~60%.
img_cache=build/models/web-img
mkdir -p "$img_cache/models"
rm -f "$out"/*.png "$out/models"/*.png
for src in native/board.png native/table.png native/amp.png native/tapes.png native/things.png native/wall.png; do
    base=$(basename "$src" .png)
    cached="$img_cache/$base.webp"
    if [ ! -f "$cached" ] || [ "$src" -nt "$cached" ]; then
        cwebp -lossless -m 4 -quiet "$src" -o "$cached"
    fi
    cp "$cached" "$out/$base.webp"
done
cached_marks="$img_cache/models/marks.webp"
if [ ! -f "$cached_marks" ] || [ "$models/marks.png" -nt "$cached_marks" ]; then
    cwebp -lossless -m 4 -quiet "$models/marks.png" -o "$cached_marks"
fi
cp "$cached_marks" "$out/models/marks.webp"
ls -l "$out/surface.wasm" | awk '{print "surface.wasm", $5, "bytes"}'
