#!/usr/bin/env bash
# Fetches new public battles, learns from them and brings the metagame up to date: usage, tournament
# teams, playstyles and the bot's own teams. Run it about once a week:
#
#   bash scripts/weekly.sh                      # Gen 9 OU
#   bash scripts/weekly.sh gen9championsou      # Champions OU
#
# The usage and tournament part needs a Showdown folder. It looks where
# docs/local-server.md puts it; for another place, put SHOWDOWN=/its/path in front. Update that folder first
# (git pull, then node build), because its rules say what is banned today.
#
# Further options go to both steps of the bot, for example: bash scripts/weekly.sh gen9ou --threads 8
set -euo pipefail
cd "$(dirname "$0")/.."
format=${1:-gen9ou}
shift || true
bot=build/oubot
if [ ! -x "$bot" ]; then
    echo "Build the bot first: cmake -S . -B build && cmake --build build -j4"
    exit 1
fi
# The last 14 days, so a missed week is made up for. At most 5000 battles.
node scripts/update_replays.js "$format" 14 1000 5000
build/metatool styles --format "$format" --replays "build/replays/$format"
build/metatool frameworks --format "$format" --replays "build/replays/$format"

for folder in "${SHOWDOWN:-}" ../showdown-new ../pokemon-showdown ../showdown/node_modules/pokemon-showdown; do
    if [ -n "$folder" ] && [ -d "$folder/dist/sim" ]; then showdown=$folder; break; fi
done
if [ -n "${showdown:-}" ]; then
    # A website that is down should not stop the rest.
    node scripts/update_meta.js "$showdown" "$format" || echo "Usage statistics not updated"
    node scripts/update_tournaments.js "$showdown" "$format" || echo "Tournament teams not updated"
else
    echo "No Showdown folder found, so usage and tournament teams stay as they are. See the top of this script."
fi

"$bot" learn --format "$format" "$@"
"$bot" mistakes --format "$format" --choices 5000 "$@"

# The bot's own teams take a new exam against the new metagame, and four rounds of changes try to improve them.
if [ -d "teams/pool/$format" ]; then "$bot" grow --format "$format" --rounds 4; fi
