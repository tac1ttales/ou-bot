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

## Why were seven games lost?

We read the games turn by turn, then let the bot play some of the lost positions out many times. This review did not find a turn where the bot misread the battle. These are the patterns:

- **Too optimistic near the end.** In 15 games the bot gave itself 95% or more at least four turns before the end. It lost 3 of them.
- **A Gliscor that stalled.** It repeated Protect and Substitute while Toxic did the damage. The bot didn't expect that plan.
- **Entry hazards** (such as Stealth Rock, which hurts every Pokémon that comes in) cost it a lot in 3 of the 7 losses.
- **Kingambit.** It won 3 and lost 4 against teams with Kingambit, and won 21 and lost 3 against the rest. That is a small sample.
- **Stronger opponents.** It won 20 of 23 against opponents rated under 1300, and 4 of 8 from 1300 up.

One of its own teams, with Ting-Lu, won only 4 of 7. That looks like luck. In the simulator it won 66% against 250 real teams. The bot's seven teams ranged from 56% to 69% there, each known to about 6 points.

### Playing the positions out

Each position was played 100 times. "Said" is the bot's estimate in the real game. If it judged well, both numbers would be close.

| Position | Said | Won when played out |
| --- | --- | --- |
| Two Pokémon against the stalling Gliscor, our bot on both sides | 100% | 89% |
| The same, but the opponent stalls by a fixed plan | 100% | 68% |
| The same, and Primarina always uses Psychic Noise, which blocks healing | 100% | 100% |
| Four against Kingambit and a Dragonite with Dragon Dance | 72% | 26% |
| The same, but Dragonite has a Choice Band | 72% | 51% |

So the Gliscor position could be won, but the bot didn't find the plan. In the Dragonite position, much depends on a set that it couldn't see.

Two other positions, played 120 times with less thinking time, were less clear: 92% said and 75% won, and 76% said and 87% won. So not every lost position was misjudged.

### What this does not show

- **That any fix helps.** We have since [taught the plan about priority moves and given endgames their own numbers](2026-12-24-priority-and-endgames.md). Both predict winners better, but matches against ourselves were even, and new ladder games haven't been played.
- **That these patterns are general.** Each position comes from a single game, and the sets nobody saw are guesses.
