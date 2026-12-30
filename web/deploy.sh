#!/bin/sh
# Builds the web version here, as it needs a Mac, and puts it on Railway as a static site: sh web/deploy.sh
#   sh web/deploy.sh stage     only gathers what would go up, in build/railway
# Only build/web and web/host/_headers go up, and nothing goes up that names this computer or its user. Railway hands the files
# out from its edge without a server, which it doesn't charge for: https://docs.railway.com/websites
set -eu
cd "$(dirname "$0")/.."
sh web/build.sh
node web/wires.mjs
up=build/railway
project=$(cat web/host/project 2>/dev/null || true)
mkdir -p "$up"
rsync -a --delete build/web/ "$up/"
cp web/host/_headers "$up/"
for word in /Users/ "$(id -un)" "$(git config user.email || echo /Users/)"; do
    if grep -rlaiF -- "$word" "$up"; then echo "These files name this computer or its user, so nothing was put online."; exit 1; fi
done
[ "${1:-}" != stage ] || exit 0
cd "$up"
[ -n "$project" ] || { echo "Write the Railway project's id in web/host/project first."; exit 1; }
exec railway up . --path-as-root --no-gitignore --website --project "$project" --environment production --service web --ci
