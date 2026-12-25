# 2026-12-24: Does the training that helped in Gen 9 OU also help in Champions OU?

## Question

Until now the Champions bot judged positions with numbers that a person had guessed. In Gen 9 OU, self-play, a
long-term plan and human replays made the bot much stronger. Do they in Champions, where Mega Evolution takes the place of
Terastallization?

## What changed

- **The plan knows Mega Evolution.** It compares every Pokemon with every other. One that holds its Mega Stone now counts as already
  Mega Evolved, with its new stats, types and ability, because evolving costs nothing. When another Pokemon of its team has used
  the one Mega Evolution, it counts as it is. Before, a Mega's old speed was used even after it evolved.
- **"Can still Mega Evolve" is worth points.** It uses the same line in the weights file as Terastallization, `can_terastallize`.
- **Human replays.** 9,006 public battles, 6 November to 24 December, gave 299,396 choices to learn from. On newer battles
  the model's first guess is right 38.9% of the time. 203 choices were impossible by our rules, fewer than 1 in 1,000.
- **Practice teams.** The teams of both players from those replays, with guesses for what was never shown. One in five sets of six was
  kept for the tests in the simulator only.
- **25,000 games against itself:** 6,000 with 1,024 search steps per choice, 8,000 with 1,536, 8,000 with 2,048 and the human guide,
  and 3,000 with 1,024 in which one side had Aurora Veil, Reflect or Light Screen.

## Rare things

A number learned from few battles can come out backwards, as [Aurora Veil](2026-12-24-aurora-veil.md) did in Gen 9 OU. So each number was
checked against how many battles had it. Aurora Veil came out at 8.4 points per turn, give or take 4.9, in the 3,000 extra games. Reflect (-1.9, give or
take 6.9) and Light Screen (6.6, give or take 6.5) stay uncertain. We set 9, 3 and 5 by hand. Tailwind was seen in fewer than 40 battles and is 2, by hand. Nobody
fell asleep in any practice battle, so those numbers are still the guessed ones. The four numbers for low PP come from Gen 9 OU.

## Result

In our simulator, with hidden sets, the same time for both, and sides swapped:

| What | Won | Lost | Tied | Time per choice |
| --- | --- | --- | --- | --- |
| Numbers from the first 6,000 games against the guessed ones | 240 | 159 | 1 | 25 ms |
| Human guide against no guide | 361 | 338 | 1 | 25 ms |
| Final numbers against those after 14,000 games | 649 | 645 | 6 | 20 ms |
| Separate endgame numbers against none | 649 | 649 | 2 | 20 ms |
| Final numbers and endgame numbers against those after 14,000 games | 480 | 517 | 3 | 20 ms |

On the local Showdown server, everything together against the version before (guessed numbers, no plan, no guide), 0.1 seconds per move,
one thread, both sides with random teams from the same 590, opponent memory off:

| Run | Won | Lost | Tied |
| --- | --- | --- | --- |
| Trained bot in the first seat | 115 | 84 | 1 |
| Trained bot in the second seat, stopped by a crash | 90 | 49 | 1 |
| Trained bot in the second seat, all 200 with the merged code | 126 | 74 | 0 |
| **Together** | **331** | **207** | **2** |

That is 61% (95% range: 57% to 66%). No choice was refused.

## Its own teams

`oubot grow` builds a pool of teams and improves them. We did this twice, and tested both pools against 15 freshly built teams, with the same
trained bot on both sides, 0.1 seconds per move, and sides swapped:

| Pool | First seat | Second seat | Together |
| --- | --- | --- | --- |
| First: 12 rounds, before the rules for teams that fit together | 137 to 63 | 124 to 76 | 261 to 139 |
| Second: 14 more rounds under those rules | 109 to 91 | 100 to 100 | **209 to 191** |

**The second pool is what the bot plays with, and it is no better than fresh teams** (52%, 95% range: 47% to 57%). The two rows can't be compared
directly, because their opponents differ. The fresh teams in the first row were built when the bot thought that one strong team in five was a stall team. That
came from only 15 strong teams, so such small counts now weigh little. The fresh teams in the second row were built after that fix, and also fit together.

We dropped the first pool although its result looks better: half of its six teams broke the rules, for example a Pokemon with Electro Shot, which needs rain,
and nobody to bring it.

The rules in [meta-teams.md](../meta-teams.md) did not know Mega Evolution. Now a Pokemon with its Mega Stone counts with its Mega types, ability and speed. Mega Sol is its
own sun, and Mega Charizard Y may bring sun just for itself. Of 590 teams that strong players use, 135 still break a rule, partly because we had to guess some of
their sets.

## The crash

The second run ended without a message after 140 battles. A Pokemon revived by Revival Blessing still counted as fainted, so the bot
could believe that the battle was over, and the search had nothing to look at. That had been fixed in the shared code the same
day. To make sure that this was it, we let both sides use only teams with Revival Blessing (12 of the 590). The code from before crashed
within the first two battles, in the search. With the fix, 100 of 100 battles finished.

## What it means

The training is worth keeping: it is on by default for Champions. Endgame numbers predict winners better but win nothing, so Champions has none.
After 14,000 games, more of the same practice did not help. Gen 9 OU showed the same.

## What it does not show

- Results against people or other bots.
- Longer thinking times. All matches used 0.1 seconds or less, and real games use several seconds.
- Which part did how much on the server. The scoring, plan and guide were only tested together there.
