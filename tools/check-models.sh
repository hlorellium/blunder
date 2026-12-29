#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d "${TMPDIR:-/tmp}/blunder-models.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
python3 assets/test_compile.py
python3 hand/bake.py hand/left.glb "$work/hand.bin"
cmp "$work/hand.bin" native/hand.bin
(cd assets && python3 -c 'from test_compile import triangle; import sys; sys.stdout.buffer.write(triangle())') > "$work/triangle.glb"
python3 assets/compile.py "$work/models.plist" --preview "$work/triangle.glb"
clang -O2 -fobjc-arc -framework AppKit -framework SceneKit tools/model-check.m -o "$work/models"
"$work/models" "$work/models.plist"
(cd assets && python3 -c 'from test_compile import moving; import sys; sys.stdout.buffer.write(moving())') > "$work/moving.glb"
python3 assets/compile.py "$work/moving.plist" --preview "$work/moving.glb"
clang -O2 -fobjc-arc -framework AppKit -framework SceneKit tools/rig-check.m -o "$work/rig"
"$work/rig" "$work" export "$work/moving.plist"
for i in 0 1; do
    python3 assets/compile.py "$work/$i.plist" --preview "$work/$i.glb"
done
"$work/rig" "$work" import "$work/moving.plist"
clang -O2 -fobjc-arc -framework Foundation tools/hand-check.m -o "$work/hand"
"$work/hand"
