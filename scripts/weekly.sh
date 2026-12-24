#!/usr/bin/env bash
# Fetches new public battles and learns from them. Run it about once a week:
#
#   bash scripts/weekly.sh                      # Gen 9 OU
#   bash scripts/weekly.sh gen9championsou      # Champions OU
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
"$bot" learn --format "$format" "$@"
"$bot" mistakes --format "$format" --choices 5000 "$@"
