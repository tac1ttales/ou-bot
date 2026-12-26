# 2026-12-26: What decides long games?

## Question

The project owner asked: if we pick out the long games from Showdown's records and study them, do we find patterns that help the bot?

## Setup

377,943 public Gen 9 OU battles (rated 1000 or more, from May to December 2026). 38,035 of them (10%) lasted 40 turns or more, 11,044 lasted 60 or more.
We looked at each battle at fixed turns and asked what predicts the winner **among all games still running at that turn**. That matters:
picking games because they became long later hides the ones that were already won, and makes every early lead look worthless.

## What decides them

| At turn 40 | Wins |
| --- | --- |
| One Pokémon ahead | 67.5% |
| Two ahead | 80.4% |
| Even in Pokémon and HP, at least 2 fewer with a status | 60.0% (500 cases, ±4) |
| Even, the opponent has more attacks that are nearly used up | 59.1% (589, ±4) |
| Even, Spikes only on their side | 57.7% (955, ±3) |
| Even, Terastallization left and theirs used | 56.8% (1,489, ±3) |
| Even, best Pokémon 25 HP points healthier | 55.6% (520, ±4) |
| Even, Stealth Rock only on their side | 52.2% (1,661, ±2) |
| Even, more Pokémon that heal | 50.9% (2,630, ±2) |

How the value of things changes from turn 10 to turn 40, with everything else equal: a lost item costs 2.5 times as much, one very
healthy Pokémon goes from worth nothing to worth a lot, and Stealth Rock and Terastallization lose some of their value.

Kingambit, Gliscor, Kyurem and Gholdengo are worth more than their HP late. Ting-Lu, Corviknight, Pelipper and Galarian Slowking are worth less.

## Where the bot's formula disagrees

36,751 long games, turns 40 to 60, seen as each player saw them. Points on top of the formula (a healthy Pokémon is worth about 130):

| Fact | Now | Correction |
| --- | --- | --- |
| Defense boost, per stage | 0 (late: 7) | +24 ±5 |
| Burned, not a physical attacker | -11 (late: -4) | -25 ±13 |
| Paralyzed | -27 (late: -19) | -21 ±11 |
| Resting | -2 (late: 0) | -19 ±12 |
| Last Pokémon | -27 | +31 ±18 |

The formula's estimates from 10 and 20 turns ago also help a little (log loss 0.5290 to 0.5243, ±0.0019): a falling estimate means the position is worse than it looks.

## Does it win more?

Simulator, 20 ms a choice, hidden sets, against the same bot (version 2026-12-26.1) without the corrections. The corrections were rounded and slightly reduced.

| Change | Teams | Won-lost-tied | Win rate |
| --- | --- | --- | --- |
| All five | ordinary | 962-1035-3 | 48.2% ±2.1 |
| All five | one side stall | 576-609-15 | 48.6% ±2.5 |
| Defense boost alone | one side stall | 566-623-11 | 47.6% ±2.4 |

**No.** None is better, and all three point slightly the other way. The corrections stay out.

## What it means

Predicting the winner better did not make the bot choose better, as in earlier experiments. One possible reason, not tested:
whoever boosts Defense in a human game is usually already in control, and the numbers can't tell that apart from the boost itself.

## What it does not show

- Matches at 3 seconds a choice, as on the ladder.
- PP and healing are counted only from moves that were seen.
- Defense boost alone was not played with ordinary teams.
