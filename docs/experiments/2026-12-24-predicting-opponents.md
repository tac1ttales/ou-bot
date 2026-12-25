# 2026-12-24: Does the bot play better when it predicts people?

The method is explained in [predicting-opponents.md](../predicting-opponents.md).

## Setup

- **Our bot:** `--reply 90` against `--reply 0`, everything else the same
- **Format:** Gen 9 OU
- **Ladder games:** 115 games of the bot, never used for learning
- **Replays:** the newest tenth, never used for learning
- **Simulator matches:** same teams on both sides, hidden sets, 25 ms per choice
- **Foul Play:** Smogon sample teams, 0.3 seconds per choice, one thread, memory and known teams off, on a local server

## Result

Predictions, on the same turns, seen through the bot's eyes. "Surprise" is only about "stay or switch?", and lower is better.

| | Choices | Likeliest right, before | now | Surprise before | now |
| --- | --- | --- | --- | --- | --- |
| Ladder games | 2,017 | 40.7% | 46.8% | 0.435 | 0.345 |
| Replays | 6,009 | 38.1% | 47.5% | 0.486 | 0.363 |

Choices, played against what the person really did (points of win chance per turn, judged by our own search):

| | Turns | Share 50% | Share 90% |
| --- | --- | --- | --- |
| 130 battles from replays | 4,459 | +0.24 ± 0.12 | +0.45 ± 0.15 |
| 111 ladder games | 2,100 | not run | +0.35 ± 0.22 |

Matches:

| Opponent | Version | Won | Lost | Tied |
| --- | --- | --- | --- | --- |
| The bot without it | first version, share 100% | 273 | 326 | 1 |
| The bot without it | first version, share 50% | 444 | 455 | 1 |
| The bot without it | final, share 90% | 448 | 451 | 1 |
| The bot without it | final, share 50% | 470 | 430 | 0 |
| Stand-in for a person | first version / without it | 617 / 611 | 83 / 89 | 0 |
| Foul Play | first version / without it, stopped early | 42 / 47 | 12 / 15 | 0 |
| Foul Play | final, share 90% | 95 | 44 | 0 |
| Foul Play | without it | 96 | 35 | 0 |

## What it means

The bot knows better what people will do, and its choices are better against what they really did. It costs nothing
measurable against an opponent that plays like itself.

Against Foul Play the difference is 5 points in the wrong direction, with an uncertainty of 11 points either way. The first version also did a little
worse there. That is not proof of harm, but it is no help either.

The Foul Play match was planned as 130 battles for each side. It was interrupted twice (once a team folder went missing, once the computer stopped) and continued,
and every finished battle is counted. The side with the prediction played 8 battles more while the other caught up; after 130 it stood at 87 to 43.

## What it does not show

- That it wins more ladder games. No games were played there with it yet. That is why it is off by default, and why there is a ladder trial
  (`--reply-trial`).
- The gain per turn is judged by our own search, which can be wrong in the same way twice.
- Bots aren't people, so matches against bots can only show that it does no harm.
