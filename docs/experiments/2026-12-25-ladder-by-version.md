# 2026-12-25: How has each version done on the ladder?

## Result

These are all the public rated games for which we have saved logs:

| Version | Won | Lost | Win rate (95% interval) |
| --- | --- | --- | --- |
| Evening of December 24 (5ff71f2) | 82 | 28 | 75% (66 to 82) |
| 2026-12-25.1, with three master teams | 138 | 37 | 79% (72 to 84) |

The highest rating in the saved games is 1894. Version 2026-12-25.2 has no ladder games in this table yet.

## What it means

The newer version won a little more often, but the two ranges overlap, so this doesn't prove that it is better. The opponents also differ,
and many of the games were against the same few bots.

## The trial with predictions

In the games of version 2026-12-25.1, the bot [predicted the opponent's next move](../predicting-opponents.md) in a random half:

| | Won | Games |
| --- | --- | --- |
| With the prediction | 47 | 58 |
| Without it | 47 | 58 |

That is exactly even so far. The first games of this version were played before the trial started, so they aren't counted. With this few
games the result is only known to within about 14 points either way, so the trial goes on.

## What we saw in the games

- **It walked into the same trick 25 times.** One opponent's Hatterene never got paralyzed, because it held a Covert Cloak. The bot kept using Nuzzle anyway. Now it [looks for the reason](../surprises.md) when a move doesn't work.
- **It doesn't switch too much, on average.** We played 182 switches out both ways, 40 times each. Switching was 3.2 points better on average, give or take 2. A few single switches were clearly wrong.
- **Many moves that look like mistakes aren't.** When we played suspicious positions out hundreds of times, most were about as good as the other choices.

## What it does not show

- Some games are missing from the logs, so these numbers can differ a little from the public page.
- Whether a rating like this lasts. The ladder needs many games to settle.
