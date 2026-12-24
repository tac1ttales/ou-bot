# 2026-12-24: Does the bot get stronger when it knows Showdown's rules better?

## Setup

- **New bot:** version 09c6347 plus the rule and reading fixes described in [Does the bot know Showdown's rules?](../showdown-rules.md)
- **Opponent:** version 09c6347, with the same settings
- **Format and teams:** Gen 9 OU, Smogon's 20 sample teams. Both bots used the same team in every game
- **Battles planned:** 400: 20 for each team, 10 from each seat
- **Time per move and hardware:** 0.2 s, one thread each, two battles at a time on 4 processor threads
- **Command to repeat it:** start the old version with `./build/oubot accept --name old --user new --games 10 --ms 200 --threads 1
  --memory off --team teams/smogon/01.txt`, and the new one with `./build/oubot challenge --name new --user old` and the same
  options. Then swap who challenges, and go on with the next team

The two versions differ in the simulator itself, so they can't share one program like in our other matches. That is why each
version ran on its own, and they met on a local server.

## Are the rules better?

| | Before | After |
| --- | --- | --- |
| Turns that end exactly as in Showdown, out of 24,050 new ones | 94.3% | 99.6% |
| Positions where the bot read every detail correctly, out of 7,461 | 46% | 98% |

In the second row we don't count one harmless mistake, a turn counter that was always one too low. With it, the bot was fully
right in only 15%.

## Does it win more?

| Version | Wins | Losses | Ties | Crashes or refused choices | Win rate (95% interval) |
| --- | --- | --- | --- | --- | --- |
| Only the simulator fixes | 44 | 46 | 0 | 0 | 48.9% (38.6 to 59.2) |
| Simulator and reading fixes | 212 | 170 | 3 | 0 | 55.5% (50.5 to 60.4) |

The first match was stopped after 90 of 200 games, because the reading fixes were ready and the full version was the one that
mattered. The second was stopped after 385 of 400. The last team is so defensive that games took up to 1,000 turns, where
Showdown calls a tie.

## What it means

Probably a real gain, but the interval starts close to 50%. The first match is far too short to say
whether the simulator fixes help on their own.

Our guess is that the reading matters more. Many of the wrong rules are about moves that few teams use, but wrong HP for a
resting Regenerator Pokémon or a wrong guess at Heavy-Duty Boots can happen in many battles.

## What it does not show

- How it does with more thinking time, against other bots, or against people.
- How it does when each bot brings its own team.
- What training again with the better simulator adds. That was tested separately.
