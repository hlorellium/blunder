#!/bin/sh
# Blood walks nested directories, including earlier builds of the app.
# Keep the normal incremental build when there are no snapshots to exclude.
set -eu
cd "$(dirname "$0")/.."
PATH="$HOME/.blood/bin:$PATH"
if [ ! -d build ] || [ -z "$(find build -name '*.blood' -print -quit)" ]; then
    exec blood "$@"
fi
stage=$(mktemp -d "${TMPDIR:-/tmp}/blunder-src.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
cp ./*.blood package.lock "$stage/"
cp -R native room models assets "$stage/"
(cd "$stage" && blood "$@")
