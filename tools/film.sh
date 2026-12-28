#!/bin/sh
# Films a walk from the board to a place and back, a picture for every sixtieth of a second, to judge how it moves.
#   sh tools/film.sh <folder> songs|jam|recordings|tune [width x height]
# It uses its own songs, so it never touches yours. Build the app first.
set -eu
cd "$(dirname "$0")/.."
mkdir -p "$1"
out=$(cd "$1" && pwd)
home=$(mktemp -d)
trap 'rm -rf "$home"' EXIT
BLUNDER_HOME="$home" build/Blunder.app/Contents/MacOS/blunder --pretend --hour 0.34 --size "${3:-1180x780}" --to "$2" --film "$out" &
app=$!
# It ends by itself after a few seconds. An older build doesn't know --film and would stay open.
(sleep 60; kill $app 2>/dev/null) >/dev/null 2>&1 &
guard=$!
wait $app
kill $guard 2>/dev/null || true
