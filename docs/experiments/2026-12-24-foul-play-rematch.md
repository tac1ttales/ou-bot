# 2026-12-24: How does the bot do against Foul Play with its own set collection?

The [first test](2026-12-24-gen9-ou-first-batches.md) ran Foul Play without its author's collection of sets from real replays. This one includes it.

## Setup

- **Our bot:** the search bot, 0.3 seconds per choice
- **Opponent:** [Foul Play](https://github.com/pmariglia/foul-play), 0.3 seconds for each guess at our sets. That gives it double time on about a third of its choices
- **Format:** `gen9ou` on a local Showdown server
- **Teams:** both sides drew a random team from the 20 in `teams/smogon`
- **Commands:** in [Playing against Foul Play](../foul-play.md)
- **Hardware:** not recorded

## Result

| Wins | Losses | Win rate (95% interval) |
| --- | --- | --- |
| 20 | 30 | 40% (28% to 54%) |

No choice was refused and no battle crashed.

## What it means

Foul Play is probably the stronger bot.

## What it does not show

- **That Foul Play is certainly ahead.** The range still includes an even match.
- **That the set collection made the difference.** The result moved from 23 wins to 20, which is well within luck for 50 battles.
- **How our own teams do.** Both sides used Smogon's sample teams.
