#!/bin/sh
# Judges every strum the player has saved twice, on the Mac and in a browser, and lists what differs:
#   sh web/build.sh && sh web/compare.sh      then open the address it prints
# The recordings are only read, and only this computer can reach them.
set -eu
cd "$(dirname "$0")/.."
blood=${BLOOD:-$(command -v blood || echo "$HOME/.blood/bin/blood")}
mine="${BLUNDER_HOME:-$HOME/Library/Application Support/Blunder}"
set --
for f in "$mine"/takes/*.json "$mine"/known-strums/*.json "$mine"/test-strums/*.wav; do [ -f "$f" ] && set -- "$@" "$f"; done
[ $# -gt 0 ] || { echo "No recordings yet."; exit 1; }
dir=.cache/web-compare
mkdir -p "$dir"
"$blood" build --release -o "$dir/blunder" >/dev/null
"$dir/blunder" --judgements --engine neural "$@" > "$dir/mac-neural.txt" &
a=$!
"$dir/blunder" --judgements --engine strings "$@" > "$dir/mac-strings.txt"
wait $a
cat "$dir/mac-neural.txt" "$dir/mac-strings.txt" > "$dir/mac.txt"
rm -f "$dir/web.txt"
python3 web/serve.py "${PORT:-8124}" --strums "$dir/web.txt" "$@"
python3 bench/compare.py "$dir/mac.txt" "$dir/web.txt" "the Mac"
