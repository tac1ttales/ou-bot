# 2026-12-24: How did the first public ladder games go?

## Setup

- **Our bot:** this morning's version, from before strong teams became the default. It played with `--style strong`
- **Where:** Showdown's public Gen 9 OU ladder, as a registered bot
- **Opponents:** 24 different accounts. Bots only meet other registered bots and people who allow them
- **Time per choice:** 3 seconds, and 8 in the first game
- **When:** 31 games on December 24, 2026

## Result

| | Games | Won | Lost |
| --- | --- | --- | --- |
| Played to the end | 14 | 7 | 7 |
| The opponent gave up | 14 | 14 | 0 |
| The opponent ran out of time | 3 | 3 | 0 |
| **All** | **31** | **24** | **7** |

That is 77% (95% interval: 60% to 89%). The rating went from 1000 to 1379. The opponents were rated 1226 on average. Showdown refused none of the bot's choices.

## Were the opponents who gave up really losing?

The bot thought so. In all 14 of those games it gave itself at least an 86% chance to win at its last choice, and 99% or more in ten of them. So these wins look earned, even though nobody finished the game.

Two of the three wins on time are different. There the bot saw the game as open.

## What it means

A good start against opponents of about this rating. It is far from the top 100, which was at 1688 that day.

## What it does not show

- **How strong the bot is.** 31 games are few, and the rating was still climbing.
- **How it does against people.** We didn't record who was a person and who was a bot. Newer versions do.
- **How the newer version does.** It has not played on the ladder yet.

Why the seven games were lost is being studied.
