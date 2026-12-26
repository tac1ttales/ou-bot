#!/usr/bin/env bash
# Brings the bot up to date with the metagame. In public games the bot starts the first part by itself
# when its data is a week old. For everything, run it about once a week:
#
#   bash scripts/weekly.sh                      # Gen 9 OU
#   bash scripts/weekly.sh gen9championsou      # Champions OU
#
# Part 1, data (about 15 minutes, mostly waiting for downloads): new battles, what is popular now, Smogon's
#   sample teams, tournament teams and playstyles.
# Part 2, learning (hours on a laptop): what people do, new teams of the bot's own, and practice for the
#   master teams. New teams only replace the old ones after a match on a server, see scripts/try_new_teams.sh.
#
#   --data-only      stop after part 1
#   --if-older N     do nothing when the data is less than N days old
#
# Other options go to the bot in part 2, for example: bash scripts/weekly.sh gen9ou --threads 8
set -euo pipefail
cd "$(dirname "$0")/.."
format=gen9ou
if [[ $# -gt 0 && $1 != --* ]]; then format=$1; shift; fi
data_only=no oldest="" forBot=()
while [ $# -gt 0 ]; do
    case $1 in
        --data-only) data_only=yes; shift ;;
        --if-older) oldest=$2; shift 2 ;;
        *) forBot+=("$1"); shift ;;
    esac
done
bot=build/oubot
if [ ! -x "$bot" ]; then
    echo "Build the bot first: cmake -S . -B build && cmake --build build -j4"
    exit 1
fi

# The day of the last complete update, such as 2026-12-25
stamp=data/meta/$format/updated.txt
if [ -n "$oldest" ] && [ -f "$stamp" ]; then
    age=$(( ($(date +%s) - $(date -d "$(cat "$stamp")" +%s)) / 86400 ))
    if [ "$age" -lt "$oldest" ]; then echo "The metagame data is $age days old, that is new enough."; exit 0; fi
fi
# Two updates at the same time would write to the same files. The lock goes away with this script.
mkdir -p build
exec 9> build/weekly.lock
if ! flock -n 9; then echo "Another update is still running."; exit 0; fi

# ---------------------------------------------------------------- part 1: data

complete=yes
missed() { echo "$1 not updated"; complete=no; }    # a website that is down should not stop the rest

# Our own copy of Showdown, straight from its makers: its rules say what is banned today.
# The npm package that docs/local-server.md installs can be months behind.
showdown=build/showdown
{
    # npm changes a file in there, and "git pull" refuses to touch changed files. So this throws our changes away.
    if [ -d $showdown/.git ]; then git -C $showdown fetch -q --depth 1 origin && git -C $showdown reset -q --hard FETCH_HEAD
    else git clone -q --depth 1 https://github.com/smogon/pokemon-showdown $showdown; fi &&
    (cd $showdown && npm install --omit=dev --omit=optional --no-audit --no-fund --silent && node build > /dev/null)
} || missed "Showdown's rules"
# What everything is and does, and what is allowed today. Tells what changed since the last time.
if [ -d $showdown/dist/sim ]; then node scripts/update_rules.js $showdown "$format" || missed "What the bot knows about the game"; fi

# The last 14 days, so a missed week is made up for. At most 5000 battles.
node scripts/update_replays.js "$format" 14 1000 5000 || missed "Saved battles"
build/metatool styles --format "$format" --replays "build/replays/$format" || missed "Playstyles"
build/metatool tera --format "$format" --replays "build/replays/$format" || missed "Tera types"
build/metatool frameworks --format "$format" --replays "build/replays/$format" || missed "Team plans"
if [ -d $showdown/dist/sim ]; then
    node scripts/update_meta.js $showdown "$format" || missed "Usage statistics and sample teams"
    node scripts/update_tournaments.js $showdown "$format" || missed "Tournament teams"
    # Our own teams that have something banned on them leave: the pool, the master teams, and the teams those practice against.
    masters=data/masters/$format
    if [ -d "teams/pool/$format" ]; then node scripts/drop_banned.js $showdown "$format" || missed "Our own teams"; fi
    for kind in teams rivals; do
        if [ -d "$masters/$kind" ]; then node scripts/drop_banned.js $showdown "$format" "$masters/$kind" "$masters/former/$kind" || missed "Master teams"; fi
    done
    node scripts/update_recent.js $showdown "$format" || missed "What is popular now"
    node scripts/update_faced.js $showdown "$format" || missed "The teams we met on the ladder"
fi
if [ $complete = yes ]; then date +%F > "$stamp"; echo "The metagame data is up to date."; fi
if [ $data_only = yes ]; then [ $complete = yes ]; exit; fi      # fails when something was not updated

# ---------------------------------------------------------------- part 2: learning

"$bot" learn --format "$format" "${forBot[@]}"
"$bot" mistakes --format "$format" --choices 5000 "${forBot[@]}"
if [ -d "teams/pool/$format" ]; then bash scripts/try_new_teams.sh "$format"; fi
if [ -d "data/masters/$format" ]; then "$bot" masters --format "$format"; fi      # practices again, and fills free places from the pool
