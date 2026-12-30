#!/bin/sh
# Renders the room into native/, one picture for each place to look from (see stations.h). WIDTH=1080 for a quick look.
# `sh room/build.sh table` renders only that one, and `wall` the patch of the board's with the ukulele on the wall.
cd "$(dirname "$0")/.." || exit 1
mkdir -p build
clang -O3 -ffast-math -DW=${WIDTH:-2160} -o build/room room/room.c -lpthread -lm 2>&1 | grep -E "error"
save() { sips -s format png "build/$1.bmp" --out "native/$1.png" >/dev/null && rm "build/$1.bmp"; }
if [ -z "${1:-}" ] || [ "$1" = wall ]; then build/room build/wall.bmp 0 ukulele && save wall; fi
at=0
for name in $(build/room); do
    if [ -z "${1:-}" ] || [ "$1" = "$name" ]; then
        build/room "build/$name.bmp" $at && save "$name"
    fi
    at=$((at+1))
done
