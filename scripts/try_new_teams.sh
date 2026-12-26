#!/usr/bin/env bash
# Looks for better teams of the bot's own, and keeps them only if they win a match.
#
#   bash scripts/try_new_teams.sh [format] [rounds] [games]      # default: gen9ou 4 1000
#
# "oubot grow" judges teams in our own simulator. That has been too kind to new teams before: some passed
# its exam and then lost clearly on a real server. So here it changes a copy of the pool. Then the
# old and the new pool play each other on a local server, and the copy only becomes the pool if it wins
# at least half of the battles. The server is build/showdown, which scripts/weekly.sh downloads.
set -euo pipefail
cd "$(dirname "$0")/.."
format=${1:-gen9ou} rounds=${2:-4} games=${3:-1000}
old=teams/pool/$format new=build/new-pool/$format
port=8123      # not 8000, where your own server may be running
showdown=build/showdown
# For other programs: "none 0 0" (no new teams), "kept 510 490" (the new teams won) or "rejected 480 520".
result=build/new-teams-result.txt
rm -f $result
[ -f $showdown/pokemon-showdown ] || { echo "No $showdown. scripts/weekly.sh downloads it."; exit 1; }

rm -rf "$new"; mkdir -p "$new"; cp -r "$old/." "$new"
build/oubot grow --format "$format" --pool "$new" --rounds "$rounds"
node scripts/drop_banned.js $showdown "$format" "$new"
# Only the team files count here, not the bookkeeping in pool.json.
if diff -q --exclude=pool.json --exclude=ideas --exclude=retired "$old" "$new" > /dev/null; then
    cp -r "$new/." "$old"      # keeps the new exam results and ideas
    echo "none 0 0" > $result
    echo "No better teams this time."
    exit 0
fi

(cd $showdown && exec node pokemon-showdown start --no-security $port) > build/showdown.log 2>&1 &
server=$!
trap 'kill $server 2>/dev/null || true' EXIT
for _ in $(seq 60); do curl -s -o /dev/null "http://localhost:$port" && break; sleep 1; done

# Half the battles from each seat, because one seat may have a small advantage.
match() {
    build/oubot arena --format "$format" --port $port --vs search --ms 100 --threads 1 --parallel 4 --games $((games / 2)) \
        --team "$1" --vs-team "$2" --seed "$3" > "$4"
}
echo "The new teams play $games battles against the old ones. This takes a while..."
match "$new" "$old" 1 build/new-teams-1.txt
match "$old" "$new" 2 build/new-teams-2.txt

# The last lines say "search vs search: 253 wins, 247 losses, ...", seen from the first bot.
won=$(sed -n 's/^search vs search: \([0-9]*\) wins, \([0-9]*\) losses.*/\1/p' build/new-teams-1.txt)
won=$((won + $(sed -n 's/^search vs search: \([0-9]*\) wins, \([0-9]*\) losses.*/\2/p' build/new-teams-2.txt)))
lost=$(sed -n 's/^search vs search: \([0-9]*\) wins, \([0-9]*\) losses.*/\2/p' build/new-teams-1.txt)
lost=$((lost + $(sed -n 's/^search vs search: \([0-9]*\) wins, \([0-9]*\) losses.*/\1/p' build/new-teams-2.txt)))
echo "The new teams won $won and lost $lost."
if [ $((won + lost)) -gt 0 ] && [ "$won" -ge "$lost" ]; then
    rm -rf "$old.before"; mv "$old" "$old.before"; cp -r "$new" "$old"
    echo "kept $won $lost" > $result
    echo "They are the bot's teams now. The old ones are in $old.before."
else
    echo "rejected $won $lost" > $result
    echo "So the old ones stay. The new ones are in $new, if you want to look."
fi
