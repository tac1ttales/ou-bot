# 2026-12-24: How does the first Gen 9 OU bot do against other bots?

## Setup

- **Our bot:** the search bot, one thread. The battles were played before the code entered this repository. The code was imported afterwards, in the commit that added this file
- **Format:** `gen9ou` on a local Showdown server
- **Hardware:** a cloud machine; processor model not recorded for these batches

| Opponent | Our time per choice | Teams |
| --- | --- | --- |
| [Foul Play](https://github.com/pmariglia/foul-play), version `8f541f8` | 0.3 s | Both sides drew a random team from the 20 in `teams/smogon` |
| SimpleHeuristicsPlayer from poke-env, version not recorded | 0.3 s | Ours: `teams/balance.txt`. Theirs: random legal teams |
| maxdamage, which always picks the strongest hit | 0.3 s | Same as above |
| random, which picks anything legal | 0.05 s | Same as above |

[Playing against Foul Play](../foul-play.md) has the commands for that batch. The README shows how to run the simple bots.

## Result

| Opponent | Wins | Losses | Win rate (95% interval) |
| --- | --- | --- | --- |
| Foul Play | 23 | 27 | 46% (33% to 60%) |
| SimpleHeuristicsPlayer | 38 | 2 | 95% (83% to 99%) |
| maxdamage | 40 | 0 | 100% (91% to 100%) |
| random | 40 | 0 | 100% (91% to 100%) |

No choice was refused and no battle crashed. Two Foul Play runs stopped early, between battles, because a challenge got lost. The bot now waits 3 seconds before challenging again.

## What it means

The bot reliably beats simple opponents, and is roughly even with this setup of Foul Play.

## What it does not show

- **Who is better.** Fifty battles leave a range from clearly worse to somewhat better.
- **Foul Play's usual strength.** It ran without its author's own set collection, because that site was blocked, which probably made it weaker. On the other hand, it got double thinking time on about a third of its choices.
- **Play against varied teams.** The random opponents' teams come from the same pool that our bot uses for its guesses, so those results look better than they are.
- **Play against people.** None of these opponents is a person.

## Next

A [rematch with Foul Play's own set collection](2026-12-24-foul-play-rematch.md), played later the same day.
