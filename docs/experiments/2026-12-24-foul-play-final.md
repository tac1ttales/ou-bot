# 2026-12-24: Is the bot ahead of Foul Play now?

## Setup

- **Our bot:** the version of 13:00 UTC with the long-term plan, the replay guide (30) and scouting (8), all by default.
  One search thread, 0.3 s per choice, opponent memory and known teams off
- **Opponent:** Foul Play, commit 8f541f8, with its own set collection, `--search-time-ms 300`. It gets that time
  for each guess at our sets, which doubled its time on about a third of its choices in an earlier match
- **Format and teams:** Gen 9 OU, both sides draw from Smogon's 20 sample teams
- **Battles planned:** 100, two at a time
- **Hardware:** a cloud computer with 4 processor threads
- **Command to repeat it:** `./build/oubot challenge --user FoulPlay-1 --team teams/smogon --ms 300 --threads 1
  --games 100 --memory off --known-teams off`

## Result

| Version | Wins | Losses | Ties | Crashes or refused choices | Win rate (95% interval) |
| --- | --- | --- | --- | --- | --- |
| This one | 67 | 33 | 0 | 0 | 67% (57 to 75) |
| First learned weights, a few hours earlier | 76 | 74 | 0 | 0 | 51% (43 to 59) |
| Before learning | 40 | 60 | 0 | 0 | 40% (31 to 50) |

## What it means

For the first time the bot is clearly ahead of Foul Play. Learning how to judge positions used about
43,500 practice games in our own simulator, plus 23,472 public replays for the guide.

## What it does not show

- How it does against people, or against bots such as Pokérus.
- How it does with the teams it builds itself, or at 3 seconds per choice.
