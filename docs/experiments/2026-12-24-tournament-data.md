# 2026-12-24: Does tournament data make better teams?

## Setup

- **Question:** do teams get better when the builder also learns from what strong players bring to tournaments?
- **Our teams:** built with and without tournament data, using only battles from before December
- **Opponents:** 129 tournament teams from December, which the builder had not seen
- **Both sides:** our search bot, 0.1 seconds per move, so only the teams differ
- **Format:** `gen9ou`
- **Hardware:** not recorded

## Result

| Style | Without tournament data | With it |
| --- | --- | --- |
| Strong | 141 of 200 (64% to 76%) | 135 of 200 (61% to 74%) |
| Wacky | 125 of 200 (56% to 69%) | 119 of 200 (53% to 66%) |
| Together | 266 of 400 | 254 of 400 |

The ranges are 95% intervals.

## What it means

There is no measurable gain. The teams did slightly worse with the data, but the difference is within luck.

## What it does not show

- **That tournament data is useless.** A small gain or loss would not show up in this many battles.
- **How the bot does against those players.** Our bot played their teams, and most of the sets were partly guessed.

How the data is collected and used is in [Team building](../meta-teams.md#tournaments-and-top-players).
