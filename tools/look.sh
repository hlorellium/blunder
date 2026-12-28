#!/bin/sh
# Takes the same pictures every time, to see what a change did to the look.
#   sh tools/look.sh <folder> [screen...]
# A screen is what `--open` takes: songs, chords, workshop, learn:Em, rhythm:0. "home" is the start screen. Without any,
# it takes home, songs and workshop. Each is taken after school, at sunset, at night, and in a small window.
# It builds its own copy of the app and uses its own songs, so it never touches yours.
set -eu
cd "$(dirname "$0")/.."
out=$1; shift
mkdir -p "$out" build
out=$(cd "$out" && pwd)
./make-app.sh | tail -1
home=$(mktemp -d)
trap 'rm -rf "$home"' EXIT
[ $# -gt 0 ] || set -- home songs workshop
for screen in "$@"; do
    name=$(echo "$screen" | tr ':/' '--')
    for shot in day:0.34:1180x780 sunset:0.67:1180x780 night:1:1180x780 small:0.34:860x600; do
        kind=${shot%%:*}; rest=${shot#*:}; hour=${rest%%:*}; size=${rest#*:}
        BLUNDER_HOME="$home" build/Blunder.app/Contents/MacOS/blunder --pretend --open "$screen" --hour "$hour" --size "$size" \
            --shot "$out/$name-$kind.png" && echo "$name-$kind.png"
    done
done
