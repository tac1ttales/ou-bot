# 2026-12-25: The completed version against the one on the ladder

## Question

Version 5ff71f2 won 66 of its first 86 rated games on the ladder. Is version 2026-12-25.1 stronger, so that an update is worth it?

## Setup

- Local Showdown server, 0.2 s per choice, one thread each, no memory of opponents, both seats
- **Skill match:** both sides draw a random team from the same 20 Smogon sample teams, so only the play differs
- **Real-battle match:** each version brings its own teams, as on the ladder. 5ff71f2 always brings its pool

## Result

| Match | Won | Lost | Win rate |
| --- | --- | --- | --- |
| Skill, same teams (1 tie) | 168 | 152 | 52% |
| Own teams: a new pool whose teams fit together | 86 | 94 | 48% |
| Own teams: that pool, with Iron Valiant for Ogerpon and Kyurem | 110 | 122 | 47% |
| Own teams: four [master teams](../masters.md) | 70 | 62 | 53% |
| Own teams: three master teams, without Cresselia | 126 | 74 | 63% |

All matches were planned longer. We stopped them when the answer was clear enough or the teams changed.

## What it means

- **The play is about as strong as before.** A gain of a few points could hide in 321 games, but a big one could not.
- **Teams that fit together were not enough.** The new pool was about even with the old one.
- **The three master teams make the difference.** The likely range is 56 to 70%.

## What it does not show

- We tried four sets of teams and kept the best one. The last match is fresh, so its games did not decide which team left, but
  trying several things makes a lucky result more likely.
- Our own bot was the opponent. On the ladder, Iron Valiant won 9 of 11, while in these matches it won 58 of 146. People are different.
