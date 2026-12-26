# 2026-12-25: Does knowing what strong team styles are worth help?

## Question

Rain, terrains, Regenerator, stall, hazard stack and other styles win by an advantage that HP bars don't show. The bot now
[recognizes 24 plans and gives points for these styles](../team-styles.md). Does it guess better, predict winners better, and win more?

## Recognizing: a little better

It learned from the oldest 80% of 23,472 battles between people, and guessed in 1,101 of the newest where each player and team
counts once. This is the average chance it gave to what turned out to be true, with 7 plans and with 24:

| When | Item | Each hidden move | Tera type |
| --- | --- | --- | --- |
| team preview | 48.6% to 48.9% | 62.3% to 62.3% | 37.4% to 37.5% |
| turn 10 | 47.9% to 48.2% | 62.0% to 62.1% | 37.0% to 37.1% |

From six names alone, abilities and signature moves are easy to see: Sticky Web, Aurora Veil, Regenerator and terrains were
right almost every time in 1,241 sample, tournament and ladder teams. Items are hard: teams with four Heavy-Duty Boots got a chance of only 7%.

## Judging: better predictions, but not more wins

16,000 practice battles, 300 steps per choice, everything visible, most teams with one of these styles. The learning saw three quarters
of the battles. In the rest, the error when predicting the winner went from 0.442 to 0.435. Part of
that is knowing which *teams* are strong, which doesn't help during a battle. Knowing only that gives 0.437.

Then battles in our simulator, 20 to 30 ms per choice, hidden sets, the same pairs of teams from both sides:

| New | Won | Lost | Tied |
| --- | --- | --- | --- |
| all numbers learned again, teams' strength mixed in | 145 | 155 | 0 |
| all numbers learned again, teams' strength taken out | 495 | 499 | 6 |
| **only the new numbers, the old ones as they were** | 303 | 295 | 2 |
| **plan ready for other weather and terrain**, teams with weather or terrain | 613 | 585 | 2 |

The last three used sample, tournament and real ladder teams, most with one of these styles. The one with 303 to 295 was stopped after
600 of 1,000 planned battles to free the computer. It was even at that point.

A first test of the last row showed 489 to 509, but the program had been put together from old and new parts, so it didn't test the change.
We threw that result away, together with 175 server battles from the same program. The automatic checks had passed, because they were old
parts too. Since then: a fresh build folder for every test.

## Everything together on a real server

New against version 2026-12-25.2, 80 ms per choice, one thread, hidden sets, local server, memory off, each side in half of the seats:

| Teams | Won | Lost | Tied | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| 327 teams that people brought to the ladder | 634 | 582 | 2 | 52% (49% to 55%) |
| the bot's four master teams | 198 | 197 | 5 | 50% (45% to 55%) |

No illegal choices and no crashes. The first match was paused for a night and then went on. Battles still running when a match was stopped don't count.

Then the same against the newer code with the stall, surprise and Terastallization work, because some of that also gives points for healing.
Both sides drew from 14 stall teams, five master teams and 16 ladder teams: 175 won, 180 lost, 4 tied (49%, 44% to 55%). So counting healing twice does no visible harm.

## Which styles does the bot have trouble with?

In 303 public ladder games (three older versions), the bot won 214. Its ratings predicted 177. Compared with those predictions, it did better than
expected against almost every style: hyper offense, balance, stall, Sticky Web and hazard stack too. The only exception is
Aurora Veil with 6 of 10, where the ratings predicted 6.7. Three of the four losses were against one team whose Hatterene held a
Covert Cloak, and in the loss we read, the bot kept using Nuzzle on it. Ten games are too few to be sure.

## What it means

The search already sees most of what a style does, because it plays the next turns out. Rain makes Water attacks stronger in the
simulator, whether or not somebody gives it points. The new facts only matter for what lies beyond those turns, and
that decides few battles between two bots that think alike.

Both parts stay on. They never clearly lost, and the project owner asked for them. But a gain is not proven: over
all three server matches it is 1,007 won and 959 lost (51%), which fits with no difference at all.

## What it does not show

- Whether it helps against people, who play styles differently from our bot
- Whether misplays with a certain style got fewer. A match between two versions of our bot only shows the difference between them
- Ladder results per style with this version. They need new games

## Repeat it

`gather.cpp`, `fit.cpp` and `duel-styles.cpp` in the project's `styles` folder; the bot's `--vs-styles no` and `--vs-plan-fields no` in the arena.
