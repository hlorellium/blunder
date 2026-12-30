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
(cd "$stage" && "$blood" build web --emit cdylib --target wasm32-unknown-unknown -o surface.wasm)
[ -f web/package.lock ] || [ ! -f "$stage/package.lock" ] || cp "$stage/package.lock" web/package.lock
rsync -a --delete --exclude='*.png' --exclude=surface.wasm --exclude=vendor web/js/ "$out/"
rsync -a --delete web/vendor/ "$out/vendor/"
cp "$stage/surface.wasm" "$out/"
cp native/board.png native/table.png native/amp.png native/tapes.png native/things.png "$out/"
ls -l "$out/surface.wasm" | awk '{print "surface.wasm", $5, "bytes"}'
