# 2026-12-24: Does reading the plan of the whole team help?

## Question

An earlier look said that [the opponent's playstyle](2026-12-24-style-guesses.md) says too little about hidden sets. That
test used 914 published teams. Now we have 23,472 battles between people, and [frameworks](../frameworks.md) use more than the
style: plans such as Sticky Web, each teammate, and everything the battle has shown so far. Does that guess better, and
does it win more?

## Are the guesses better?

It learned from the oldest 80% of the battles, and guessed in the newest 4,695. This is the average chance it gave to what turned out
to be true:

| When | Item | Each hidden move | Tera type |
| --- | --- | --- | --- |
| team preview | 49.8% to 57.5% | 62.9% to 67.8% | 39.7% to 43.2% |
| turn 5 | 48.7% to 57.2% | 62.3% to 67.7% | 38.7% to 42.5% |
| turn 10 | 48.1% to 57.3% | 62.1% to 67.9% | 38.3% to 42.2% |
| turn 20 | 48.4% to 59.5% | 61.3% to 68.1% | 39.8% to 44.7% |

Many people copy known teams, and those are easy to learn. In 499 of these battles, neither player's six Pokémon had appeared in the
older ones. There the gain is smaller: at team preview, items went from 41.3% to 43.5% and moves from 56.7% to 58.5%.
Tera types stayed about the same.

`metatool frameworks --replays DIR` repeats the first table.

## Does it win more?

- **Both sides:** our search bot, 0.1 seconds per choice, one thread, hidden sets, local server. Only `--frameworks` differed
- **Seats:** about half of the games from each side
- **First match:** 54 tournament, sample and own teams. Every team with the same six Pokémon was left out of the learning
- **Second match:** 327 teams that people brought in the newest fifth of the battles, filled in with ordinary guesses where the
  battles didn't show everything. It had only learned from the older battles

| Match | With frameworks | Without | Ties | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| tournament and own teams | 395 | 405 | 0 | 49.4% (46% to 53%) |
| teams people really brought | 598 | 600 | 3 | 49.9% (47% to 53%) |

The first match was planned for 1,200 battles. We stopped it at 800, when both seats had played equally often, to spend the time on
the more realistic teams. In the second one, the bot crashed after 1,900 battles in total. The bug was older: a Pokémon that came back with
Revival Blessing still counted as knocked out. It is fixed, and the last 92 battles used the fixed bot.
After the first match, reading the style also became three times faster.

## What it means

The bot knows clearly more about what people carry, but that did not win more games here. Knowing *every* set was worth 18 points
of win rate in an earlier test, so closing a small part of that gap can only be worth one or two. These matches can't see that.

It is on, because it doesn't weaken the bot and its notes now say what the opponent's team is built around.

## What it does not show

- **Whether it helps against people at 8 seconds per choice.** With more time, the search may use better guesses better.
- **Whether a small gain or loss exists.** Anything under about 3 points is hidden by luck.
