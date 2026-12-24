# 2026-12-24: Which new features did not prove themselves?

A feature is switched on only when it wins matches ([how that works](../design.md#how-it-gets-switched-on)). These are in the code, but off by default. Scouting is here for comparison, because it was tested the same way and passed.

## Setup

- **Both sides:** our search bot, with and without the feature, in Gen 9 OU
- **Time per choice:** mostly 0.2 to 0.3 seconds, one search thread each. The network's total also includes quick duels with much less time
- **Hardware:** a cloud computer with 4 processor threads

The matches used different versions of the bot, so compare each row only with an even score.

## Result

| Feature | Switch | Won with it | Lost with it | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| Extra time on close turns, deeper endgames | `--pace`, `--endgame` | 84 | 89 | 48.6% (41% to 56%) |
| Mastered teams, first match | `--mastery` | 206 | 194 | 51.5% (47% to 56%) |
| Mastered teams, with new practice | `--mastery` | 314 | 286 | 52.3% (48% to 56%) |
| Hiding our surprises, sample teams | `--hide` | 253 | 257 | 49.6% (45% to 54%) |
| Hiding our surprises, wacky teams | `--hide` | 250 | 282 | 47.0% (43% to 51%) |
| Neural network, first version, all matches with hidden sets | `--network` | 1496 | 1311 | 53.3% (51% to 55%) |
| Second network, instead of the guide learned from people | `--moves` | 1521 | 1471, and 8 ties | 50.8% (49% to 53%) |
| Scouting, now on | `--scout 8` | 755 | 612, and 4 ties | 55.2% (53% to 58%) |

A tie counts as half a win. The results for expecting careless mistakes or bold predictions are in [How the bot judges its opponent](../skill.md#does-it-work).

One full round of training on the final version found nothing better. The part of training that hunts for the bot's weaknesses has not been shown to help yet.

## What it means

- Extra time, mastered teams ([full results](2026-12-24-mastery-and-lessons.md)) and hiding surprises show no clear gain.
- A [second network](2026-12-24-move-network.md) that suggests moves does about as well as the guide learned from people.
- [Hiding surprises](2026-12-24-scouting.md) replaces an early result of 113 to 102, which did not hold up.
- The neural network is slightly ahead of the learned formula. But against Foul Play the network's first version won [67 of 100](2026-12-24-foul-play-network.md), the same as the formula, so it stays off. It has not been tested at 3 seconds per choice.
- The network now knows when a Choice item locks a Pokémon into one move. Against its first version this came to 1,535 won, 1,455 lost and 10 tied, so it is not proven better.

## What it does not show

- **That these features are useless.** A small gain can hide in matches of this size.
- **That all of the network's lead is real strength.** Its total mixes matches with different settings and versions.
