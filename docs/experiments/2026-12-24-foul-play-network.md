# 2026-12-24: Does the neural network do better against Foul Play than the weights?

## Setup

The same as [the match with the weights](2026-12-24-foul-play-final.md), except for `--network on`.

- **Our bot:** commit 14cf9b7, one search thread, 0.3 s per choice, opponent memory and known teams off
- **Opponent:** Foul Play, commit 8f541f8, `--search-time-ms 300`
- **Format and teams:** Gen 9 OU, both sides draw from Smogon's 20 sample teams
- **Battles planned:** 100, two at a time

## Result

| Version | Wins | Losses | Ties | Crashes or refused choices | Win rate (95% interval) |
| --- | --- | --- | --- | --- | --- |
| With the network | 67 | 33 | 0 | 0 | 67% (57 to 75) |
| With the weights | 67 | 33 | 0 | 0 | 67% (57 to 75) |

## What it means

No difference that 100 battles can show. Against our own bot the network was a little ahead, 1,496 to
1,311 (53%). It stays off: the gain is small and not proven against others, and while it is on, what
`oubot train` learns on your computer is not used.

## What it does not show

- Whether it differs by a few points. That would take thousands of battles.
- How it does at 3 seconds per choice, or against people.
