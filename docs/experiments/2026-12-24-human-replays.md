# 2026-12-24: Do replays of battles between people make the bot stronger?

## Setup

- **Data:** 23,472 public Gen 9 OU replays, rated 1000 and up, from mid-November to December 24
- **Both sides:** our search bot with the weights learned by self-play. Matches with hidden sets at 40 ms and the
  variations of the guide also used the [long-term plan](../game-plan.md)
- **Teams:** Smogon's sample teams on both sides, with sides swapped
- **Server matches:** local Showdown server (`pokemon-showdown` 0.11.11), 1 thread, 0.3 seconds per move
- **Simulator matches:** our own simulator, 15 to 300 milliseconds per move, or a fixed number of tries.
  "Hidden sets" means that each side guesses the other's items, stats and unused moves, as in a real battle
- **Hardware:** a cloud computer, Intel(R) Xeon(R) Processor @ 2.10GHz

## Result

### Guiding the search with what people do

`--guide 30` makes the search try first what a strong player would probably do. In these matches the
guide is the only difference between the two sides:

| Match | Battles | Win rate with the guide (95% interval) |
| --- | --- | --- |
| Server, both `--explore 15`, human model from 5,383 replays | 219 won, 179 lost, 2 tied | 55.0% (50% to 60%) |
| Simulator, nothing hidden, both 15, 15 ms | 400 | 54.6% (±4.9) |
| Simulator, nothing hidden, both 15, 40 ms | 300 | 54.7% (±5.6) |
| Simulator, hidden sets, both 30, 40 ms, newest model | 400 | 53.1% (±4.9) |
| Simulator, hidden sets, both 30, 300 ms, newest model | 400 | 54.6% (±4.9) |

Together that is about 54.4% of 1,900 battles (52% to 57%), if these different matches are counted as one.

### The guide together with less exploring

`--explore` says how often the search tries options that look bad so far. The old value is 30.

| Match | Battles | Win rate of the new settings (95% interval) |
| --- | --- | --- |
| Server, guide and 15 against no guide and 30, newest model | 201 won, 198 lost, 1 tied | 50.4% (45% to 55%) |
| Simulator, hidden sets, the same settings, 40 ms | 400 | 55.1% (±4.9) |
| Simulator, hidden sets, 15 against 30, both without the guide, 40 ms | 400 | 53.9% (±4.9) |
| Simulator, nothing hidden, 15 against 30, both without the guide, 15 ms | 300 | 59.0% (±5.6) |
| Simulator, nothing hidden, 15 against 30, both without the guide, 40 ms | 200 | 54.0% (±6.9) |

The server matches had no refused choices and no failed games.

### Variations of the guide

| Variation, 15 ms, nothing hidden | Battles | Win rate (95% interval) |
| --- | --- | --- |
| Human model from 22,666 replays against the one from 5,383 | 400 | 54.8% (±4.9) |
| Ask the guide after 32 visits instead of 16 | 400 | 52.4% (±4.9) |
| Ask after 64 visits instead of 16 | 400 | 50.0% (±4.9) |

### What did not help

| Idea | Result in the simulator |
| --- | --- |
| Judge positions only with weights learned from people | 37.9% (±4.8) of 400 against the self-play weights |
| Mix in 25% of the human weights | 51.3% (±4.0) of 600 |
| Mix in 50% | 48.8% (±4.0) of 600 |
| Human weights, rescaled to fit | 46.2% (±4.0) of 600 |
| Use what people do only to predict the opponent | 49.5% against the same search with an "every choice is equal" prediction |
| A guide taught by our own deeper search instead of people | 50.8% (±5.7) of 300 |

## What it means

What people do is a useful first guess for the search. The gain is small, but it showed up in all five
matches where the guide was the only difference, so it is on by default. The one match that also changed
`--explore` ended even. Taken alone, most of these matches are close to what luck could do.

What a position is worth is better learned from the bot's own games than from people.

Using people only to predict the opponent was a trap. That version first won 63% of its games and looked
like a success for human data. A control with no human data at all won 63% too: the gain came from a change in the search rule.

## What it does not show

- **Strength against people.** All opponents here were versions of our own bot.
- **Strength at longer thinking times.** The guide costs about 15% of the thinking time, and it may matter
  less when the search has more of it.
- **Which `--explore` is best.** Our matches lean towards 15, but [another test with hidden sets](2026-12-24-hidden-sets.md)
  leans towards 30, and the server match showed no gain. It stays at 30.
