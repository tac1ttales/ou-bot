# 2026-12-25: Do the neural networks keep improving when they learn from themselves again and again?

## Setup

- **Rounds:** each one is 3,000 practice battles with hidden sets, played by the networks of the round before. Every
  third choice got 5,000 search steps instead of 800, and both networks learned from those. They start as exact copies of
  the formula and the human guide
- **Opponent:** the same bot without networks, or with those of another round
- **Format and teams:** Gen 9 OU, sample and tournament teams, sets hidden, sides swapped
- **Time per move and hardware:** 20 ms on one thread unless the table says otherwise, 4 battles at once, in our own simulator
- **Command to repeat it:** `nettool rounds`, then `nettool duel` ([network.md](../network.md))

## Do more rounds help?

| Networks | Against no networks | Against the round before |
| --- | --- | --- |
| Round 1 | 514-484-2 (51.5%) | |
| Round 2 | 544-454-2 (54.5%) | 480-517-3 |
| Round 3 | 556-444-0 (55.6%) | 514-478-8 |
| Round 4 | 570-429-1 (57.0%) | 495-500-5 |

Each percentage can be off by 3.1. The left column seems to climb, but round 4 against round 1 directly was
1,025-968-7 (51.4%, give or take 2.2). So **more rounds add little, if anything.**

## The networks that came out of it

The value network was then trained once more on the newest version of the bot, with 1.26 million positions: rounds 3 and 4,
plus the [stall thread's](2026-12-25-stall.md) long battles.

| Match | Wins | Losses | Ties | Win rate |
| --- | --- | --- | --- | --- |
| 3,472 numbers, 20 ms | 548 | 451 | 1 | 54.9% |
| 9,504 numbers, 20 ms | 570 | 430 | 0 | 57.0% |
| 10,400 numbers, trained again on the newest formula (this one ships), 20 ms | 553 | 444 | 3 | 55.3% |
| 9,504 numbers, 150 ms | 317 | 282 | 1 | 52.9% (give or take 4.0) |
| Foul Play on a local server, 0.3 s, with networks | 80 | 20 | 0 | 80% |
| Foul Play, the same without networks | 79 | 21 | 0 | 79% |

The formula then learned [strong team styles](2026-12-25-team-styles.md), so the network was trained again on top of it, with 1.26 million
positions. Only the 20 ms match was repeated with that one. The longer matches, Foul Play and the stall teams below are
from the network before it.

## Stall teams

Our 14 stall teams against the sample and tournament teams, with what the bot knows about playing stall in both rows. Every
row played the same pairings.

| Time per choice | Networks | With networks | Without | Difference |
| --- | --- | --- | --- | --- |
| 20 ms | 3,472 numbers | 64.6% of 600 | 58.4% of 600 | 6 points |
| 100 ms | 9,504 numbers | 62.9% of 499 | 57.8% of 499 | 5.1 points, give or take 5.4 |

So the networks probably help a stall team, but the second row alone doesn't prove it.

## What it means

The networks help when there is little time to think. With more time the search finds the same things by itself, and the
gain shrinks until we can't measure it. Against Foul Play it makes no difference. They stay off.
Stall is the exception, see the next section.

A network almost three times as large lowered the error from 0.4670 to 0.4661, where 0.4275 is the least possible. So
size isn't what is missing, and renting a graphics card for a bigger one isn't worth it yet.

## Longer thinking time (2026-12-26)

These tests used the network that ships.

**Battles.** One of our 14 stall teams against an ordinary team, 500 ms per choice on one thread, hidden sets, in our
simulator. Every pairing was played twice, with the networks on one side and then on the other:

| Who had the networks | Won by the side with networks |
| --- | --- |
| The stall team | 88 of 150 |
| The ordinary team | 84.5 of 150 |
| Together | **172.5 of 300 (57.5%, give or take 5.6)** |

So in games with a stall team, the networks help at half a second too.

**Ladder games.** The bot looked again at 958 positions from 268 real ladder games, 3 seconds each on one thread, once with
and once without the networks. Their estimates fit the winners about equally well (error 0.433 with, 0.438 without, the
difference give or take 0.012). In the 11 lost games of 40 turns or more, the networks were more hopeful: 38% against 34%.

**One lost ladder game** (113 turns, Suicune against a Dondozo that ignores boosts): the networks misjudge it more. On
turn 49 they say 82% and the formula 54%, but played out from there the bot won none of
60 games with Scald and none of 60 with Calm Mind.

So the networks play stall games better, but they don't cure the bot's false hope in this kind of position.

## What it does not show

Battles at the ladder's full thinking time (3 seconds on about 8 threads), or against people. The 14 stall teams were
also in the network's practice, so new stall teams may gain less. The teams in the simulator matches also appeared in the
practice battles, for both sides.
