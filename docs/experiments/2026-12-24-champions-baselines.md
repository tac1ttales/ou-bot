# 2026-12-24: Can the bot play Champions OU, and does it beat simple bots?

## Setup

- **Our bot:** the search bot, development version from before the code entered this repository, so there is no commit to point to
- **Opponents:** one that picks the strongest attack each turn, and one that chooses at random
- **Format:** `gen9championsou` on a local Showdown server (source of December 23, 2026)
- **Thinking time:** 0.2 seconds per move
- **Hardware:** not recorded

## Result

| Opponent | Teams | Won | Not won | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| Strongest attack | Random for both | 90 | 10 | 90% (83% to 94%) |
| Strongest attack | Latios team against random | 39 | 1 | 98% (87% to 100%) |
| Random choices | Random for both | 40 | 0 | 100% (91% to 100%) |

There were no illegal choices. The report did not separate losses from ties.

## What it means

The bot can play complete Champions OU battles, including Mega Evolution, and it beats very simple opponents.

## What it does not show

Both opponents are weak. The attacking bot never Mega Evolves and never switches by choice, so these numbers say nothing yet about play against people or strong bots.

## To do

Repeat this from a commit in this repository once the code is merged, and record the hardware and the exact commands.
