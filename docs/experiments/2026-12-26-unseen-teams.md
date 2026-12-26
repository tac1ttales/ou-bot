# 2026-12-26: Can the bot beat strong teams it has never seen?

## Question

On the ladder, strong players bring new teams all the time. Until now, a new version only played the same sample teams on both sides
and its own teams against the old version's. Neither says how it does against a strong team that it doesn't know.

## Setup

- `scripts/unseen_teams.js` picks teams of ladder players rated 1695 or more from the last two weeks. It leaves out every team that has five of its six
  Pokémon together on a team in our practice files, sample teams or older tournament lists. Four stall teams from other replays were added. Together: 30 teams
- Parts of these sets are guesses, because a replay only shows what was used
- Both versions brought their own teams, at 0.2 s per choice, without memory and without the list of known teams
- The opponent was the same for both: a copy of 2026-12-25.2 that played the 30 teams

## Result

| Version | Won | Win rate | Likely range (95%) |
| --- | --- | --- | --- |
| 2026-12-26.1 | 67.5 of 95 | 71% | 61 to 81% |
| 2026-12-25.2 | 67 of 95 | 71% | 60 to 81% |

A tie counts as half a win. Both versions together, by the kind of opponent:

| Opposing team | Won |
| --- | --- |
| Four or more walls (stall) | 16.5 of 31 |
| All others | 118 of 159 |

On the real ladder, against opponents rated 1500 or more, the bot won 148 of 215 games against teams that were new to it (69%) and 20 of 31 against familiar ones (65%).

## The complete version

Later that day the same version also got a better predictor (only used with `--reply`), new networks (off), Zoroark's disguise and the new conclusions about abilities.
That complete copy played again:

| Match against 2026-12-25.2 | Won |
| --- | --- |
| The 30 unseen teams, played by 2026-12-25.2 | 45 of 68 (66%), 4 of 13 against stall |
| Same teams on both sides | 50 to 51, and 85 to 81 before the last pieces |
| Own teams, before the last pieces | 79 to 81 and 3 ties |

So version 2026-12-26.1 is **as strong as 2026-12-25.2, not stronger**. The gain is in what it can do: run by itself, get out of endless stall games,
watch strong players, and refresh its data every week.

## Version 2026-12-26.2

The same three matches, 0.2 s a choice. The new version used the faster build (`./scripts/build_fast.sh`), the old one the normal build.

| Match | New | Old |
| --- | --- | --- |
| The 30 unseen teams, both versions at the same time | 79.5 of 119 (67%) | 74.5 of 111 (67%) |
| The 30 unseen teams, all games | 137.5 of 217 (63%) | 119.5 of 179 (67%) |
| Same teams on both sides | 83, and 1 tie | 75 |
| Own teams | 43, and 1 tie | 50 |
| Own teams, after the Moltres offense took the place of a master team | 90, and 2 ties | 77 |

The first 98 games of the new version gave only 59%, so we played the test again with both versions side by side. There they were equal.
The last row is 54%, give or take 4 points. So nothing here proves a real difference in either direction.
The pieces for regular opponents (`--lead-results`, `--regulars`) can't show in these matches, because memory was off. Stall stayed the hardest: 11 of 35 for both together.

## What it means

- **New teams by themselves are not a weak spot.** The bot does about as well against them as against teams it knows.
- **Stall is the hardest.** Games of 300 turns and more were lost because the bot ran out of moves first and had been too hopeful before.
- **Reading the lost games found a real mistake.** A poisoned Clefable at 2% HP lost no HP for hundreds of turns, so it had Magic Guard. The bot never concluded
  that, was "100% sure" of winning, and lost. Now it learns Magic Guard, Poison Heal, Regenerator and Natural Cure from what doesn't happen
  ([surprises.md](../surprises.md)). In the 190 finished battles it now knows 415 abilities instead of 327, and none of the new ones is wrong.

## What it does not show

- The opponent was our own bot, not a strong person.
- 95 games each can't show a difference smaller than about 14 points.
- The 26 ladder teams are also in the bot's newest list of recent teams. That list was switched off in the match, but its newest guesses at hidden sets
  learned from the same weeks. The next version should be tested with teams that are newer than its data.
