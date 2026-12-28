#!/bin/sh
# Renders the room into native/, one picture for each place to look from (see stations.h). WIDTH=1080 for a quick look.
# `sh room/build.sh table` renders only that one.
cd "$(dirname "$0")/.." || exit 1
mkdir -p build
clang -O3 -ffast-math -DW=${WIDTH:-2160} -o build/room room/room.c -lpthread -lm 2>&1 | grep -E "error"
at=0
for name in $(build/room); do
    if [ -z "${1:-}" ] || [ "$1" = "$name" ]; then
        build/room "build/$name.bmp" $at && sips -s format png "build/$name.bmp" --out "native/$name.png" >/dev/null && rm "build/$name.bmp"
    fi
    at=$((at+1))
done
