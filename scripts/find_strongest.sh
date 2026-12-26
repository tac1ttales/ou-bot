#!/usr/bin/env bash
# Looks for a stronger team for the ladder, and keeps it only if it proves itself.
#
#   bash scripts/find_strongest.sh [format] [games per team] [cores] [more for grow...]      # default: gen9ou 200 4
#
# 1. "oubot grow --strongest yes" searches in our own simulator, starting from the master teams
#    and from what earlier searches found.
# 2. The best three and the master teams play on a local Showdown server. The opponents are teams from
#    the ladder and from tournaments that nobody has practiced against.
# 3. The best new team was perhaps only lucky. So it and the masters play again, and only these new games count.
#    It has to win clearly more often than the masters do on average: by two standard errors.
#
# A team that passes is saved in teams/strongest/<format>. Nothing that the bot plays with changes.
# You can stop it with Ctrl+C. The same command goes on later with the part that wasn't finished.
set -euo pipefail
trap 'exit 130' INT TERM
cd "$(dirname "$0")/.."
format=${1:-gen9ou} games=${2:-200} cores=${3:-4} more=("${@:4}")
masters=data/masters/$format/teams strongest=teams/strongest/$format work=build/strongest/$format showdown=build/showdown
port=8124      # not 8000, where your own server may be running
# For other programs: "none 0 0 0 0", "kept 450 600 830 1200" or "rejected ...": wins and games, first of the new team, then of all masters together.
result=build/strongest-result.txt
rm -f $result
[ -f $showdown/pokemon-showdown ] || { echo "No $showdown. scripts/weekly.sh downloads it."; exit 1; }

# Go on with the last search only if it is really the same one: the same bot, masters and options.
this=$(cat build/oubot "$masters"/*.txt | cksum; echo "$format $games ${more[*]:-}")
if [ "$(cat "$work/search.txt" 2>/dev/null)" != "$this" ]; then
    rm -rf "$work"; mkdir -p "$work/start"
    cp "$masters"/*.txt "$work/start/"
    if [ -d "$strongest" ]; then cp "$strongest"/*.txt "$work/start/"; fi
    echo "$this" > "$work/search.txt"
fi
finished() { [ -f "$work/$1.done" ]; }      # each part leaves such a file when it is finished

if ! finished search; then
    rm -rf "$work/found"
    build/oubot grow --strongest yes --format "$format" --from "$work/start" --save "$work/found" --cores "$cores" ${more[@]+"${more[@]}"}
    node scripts/drop_banned.js $showdown "$format" "$work/found"
    node scripts/drop_banned.js $showdown "$format" "$work/found/opponents" > /dev/null      # their sets are partly guesses
    touch "$work/search.done"
fi

(cd $showdown && exec node pokemon-showdown start --no-security $port) > build/showdown.log 2>&1 &
server=$!
trap 'kill $server 2>/dev/null || true' EXIT
for _ in $(seq 60); do curl -s -o /dev/null "http://localhost:$port" && break; sleep 1; done

# half NAME TEAMS OPPONENTS GAMES SEED: one match, with its logs in a folder of that name. They have a
# place of their own because every .txt file in a folder of teams counts as a team.
half() {
    if finished "$1"; then return; fi
    rm -rf "${work:?}/$1"
    build/oubot arena --format "$format" --port $port --vs search --ms 100 --threads 1 --parallel "$cores" --games "$4" \
        --team "$2" --vs-team "$3" --seed "$5" --logs "$work/$1" > "$work/$1.txt"
    touch "$work/$1.done"
}
# play NAME TEAMS GAMES SEED: every team in the folder plays about that many games, half of them from each seat.
play() {
    local all=$(($(ls "$2"/*.txt | wc -l) * $3))
    echo "$1: $all games. This takes a while..."
    half "$1-first" "$2" "$work/found/opponents" $((all / 2)) "$4"
    half "$1-second" "$work/found/opponents" "$2" $((all / 2)) $(($4 + 50000))
}

mkdir -p "$work/round1"
cp "$masters"/*.txt "$work/round1/"
for i in 1 2 3; do if [ -f "$work/found/strong_$i.txt" ]; then cp "$work/found/strong_$i.txt" "$work/round1/"; fi; done
play round1-games "$work/round1" "$games" 1
node scripts/team_results.js $showdown "$work/round1" "$work"/round1-games-{first,second} | tee "$work/round1.txt"
best=$(awk '/^strong_/ {print $1; exit}' "$work/round1.txt")
if [ -z "$best" ]; then echo "none 0 0 0 0" > $result.new; mv $result.new $result; echo "No new team this time."; exit 0; fi

# The new team plays three times as many games as each master. With fewer, luck would hide a lead of five points.
echo "Again in new games: $best"
mkdir -p "$work/round2" "$work/best"
cp "$masters"/*.txt "$work/round2/"; cp "$work/found/$best.txt" "$work/best/"
play round2-masters "$work/round2" "$games" 2000
play round2-new "$work/best" $((3 * games)) 4000
node scripts/team_results.js $showdown "$work/round2" "$work"/round2-masters-{first,second} | tee "$work/round2.txt"
node scripts/team_results.js $showdown "$work/best" "$work"/round2-new-{first,second} | tee -a "$work/round2.txt"

# Two standard errors: how far the difference between two win rates usually moves by luck, twice.
awk -v result=$result.new '
    /^strong_/ { won = $2; played = $3; next }
    { mastersWon += $2; mastersPlayed += $3 }
    END {
        p = won / played; q = mastersWon / mastersPlayed
        error = sqrt(p * (1 - p) / played + q * (1 - q) / mastersPlayed)
        printf "The new team won %.0f%%, the masters %.0f%%. The difference is %+.1f points, give or take %.1f.\n", 100 * p, 100 * q, 100 * (p - q), 200 * error
        print (p - q > 2 * error ? "kept" : "rejected"), won, played, mastersWon, mastersPlayed > result
    }' "$work/round2.txt"
if grep -q "^kept" $result.new; then
    mkdir -p "$strongest"
    file=$strongest/$(date +%F).txt
    cp "$work/found/$best.txt" "$file.new"; mv "$file.new" "$file"      # never half a file, even if the computer stops now
    echo "It passed, and is saved as $file."
else
    echo "That is not enough, so it isn't kept. It is in $work/$best.txt, if you want to look."
    cp "$work/found/$best.txt" "$work/$best.txt"
fi
rm "$work/search.txt"      # the next time is a new search
mv $result.new $result
