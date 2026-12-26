# 2026-12-25: Does the bot give Pokémon up, and set up, at the right moment?

The project owner asked whether the bot understands sacrifices: is a badly hurt Pokémon still worth something, or
is it better to give it up for a better position? And does it boost at the right moment?

## Part 1: how often is it right today?

- **Positions:** from the bot's own practice battles. For sacrifices, the Pokémon in battle could be knocked out next turn or had
  at most 35% HP, and could attack or switch. For setting up, it had a boosting move.
- **What counts as right:** the rest of the battle was played out 160 times after each of the two choices, by
  quick versions of the bot. Pairs that differed by 10 points or more were played out again, 160 times each with four times as
  many search steps. The table has the ones that still differed by at least 8 points.
- **The bot:** 20,000 search steps, both teams visible.

| Choice | Bot as it is | With the new numbers |
| --- | --- | --- |
| Stay or leave, all clear positions | 37 of 54 right | 38 of 54 |
| Stay or leave, at most 35% HP | 10 of 19 | 11 of 19 |
| Boost or do the best other thing | 46 of 56 | 45 of 56 |

So the bot does know setup moves and mostly times them well. Its mistakes lean toward missed chances: it should have
boosted in 7 positions where it didn't, and boosted wrongly in 3. Sacrifices are its weaker point.
With a badly hurt Pokémon, it more often stayed in when leaving was better (7) than the other way round (2).

**Correction, later that day:** 9 mistakes were too few to say that. In 930 positions, played out 80 times each, staying in was
worth 4.3 points more than leaving on average, and the bot expected 5.0. No simple rule about
HP beat its own judgement, so it doesn't stay in too often. See [the page about bad luck](2026-12-25-luck.md).

## Part 2: a calculation for it

Nine new numbers in the long-term plan, explained in [game-plan.md](../game-plan.md#is-it-worth-keeping-sacrifices).
Battles in the simulator with hidden sets, 50 ms per choice, sides swapped, one thread:

| Version | Wins | Losses | Ties | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| New numbers added, everything else unchanged | 407 | 389 | 4 | 51.1% (47.6 to 54.6) |
| All numbers learned again together, from 21,000 battles | 390 | 409 | 1 | 48.8% (45.3 to 52.3) |

Both predict the winners of practice battles better, but neither shows more wins. The first is in the code, switched off (`--sacrifices yes`).

## Part 3: playing it out before clicking

The bot played its best attack, best boost and best switch out to the end and compared them. By the measure
of part 1 that was better: 42 of 54. In battles it was clearly worse:

| Setting | Wins | Losses | Ties |
| --- | --- | --- | --- |
| Hidden sets, 0.3 s and 1 s per choice, 60% of it for playing out | 27 | 53 | 0 |
| Both teams visible, 0.3 s | 15 | 25 | 0 |
| Hidden sets, 100 rounds on top of the usual time | 23 | 36 | 1 |

It was dropped, and is not in the code.

## What it means

- The bot can now weigh a sacrifice with a calculation, and the same position gives the same answer. So far that doesn't win more battles.
- Being right more often by the measure of part 1 did not mean winning more. The play-outs are only quick versions of the bot
  that see both teams, so read "37 of 54" as a hint, not as the truth. Battles decide what is switched on.

## What it does not show

- 54 and 56 positions are few: 37 of 54 could be anything between about 55% and 80%.
- Real people may punish other mistakes than the bot's own copies do.
- Only Gen 9 OU was tested.
