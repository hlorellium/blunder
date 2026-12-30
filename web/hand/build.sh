#!/bin/sh
# Compiles the hand and its solver (native/) for the browser: sh web/hand/build.sh out.wasm
# With `bake`, also writes how the Mac holds every chord to web/js/hands.bin: do that after changing the solver or the chords.
# With `compare`, holds every chord with the Mac's hand and the browser's, and lists what differs.
set -eu
cd "$(dirname "$0")/../.."
brew=${HOMEBREW_PREFIX:-/opt/homebrew}
mkdir -p build/hand
out=build/hand/hand.wasm
PATH="$brew/opt/lld/bin:$PATH" "$brew/opt/llvm/bin/clang" --target=wasm32 -O3 -msimd128 -nostdlib -ffreestanding -fno-math-errno \
    -Wno-import-preprocessor-directive-pedantic -Wl,--no-entry -Wl,-z,stack-size=1048576 -x c web/hand/hand.c -o "$out"
if [ "${1:-}" = compare ] || [ "${1:-}" = bake ]; then
    clang -O2 -fobjc-arc -framework Foundation web/hand/trace.m -o build/hand/trace
    if [ "$1" = bake ]; then
        clang -O2 -fobjc-arc -framework Foundation web/hand/bake.m -o build/hand/bake
        exec node web/hand/bake.mjs build/hand/bake web/js/hands.bin
    fi
    exec node web/hand/compare.mjs "$out" build/hand/trace
fi
[ -z "${1:-}" ] || cp "$out" "$1"
