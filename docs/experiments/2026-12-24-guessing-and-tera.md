# 2026-12-24: Do better guesses and a later Terastallization help?

In its losses to Foul Play, the bot often terastallized in the first turns for little gain. It also guessed hidden sets from Showdown's Battle Factory instead of from what people play.

## Setup

Three changes were each tested against the version without them, in Gen 9 OU on a local Showdown server:

1. **Set guessing:** guess hidden sets from ladder statistics and published sets, mixed
2. **Final pick:** a different rule for choosing the move at the end of a search
3. **Terastallizing later:** the formula that judges a position gives more value to a Terastallization that is still available

The version with the changes that were kept then played Foul Play, at 0.3 seconds per choice, as in the [rematch](2026-12-24-foul-play-rematch.md).

Time per choice for the first three tests, the exact versions compared and the hardware are not recorded here.

## Result

| Test | Won | Win rate (95% interval) | Kept? |
| --- | --- | --- | --- |
| New set guessing against the old | 106 of 200 | 53% (46% to 60%) | Yes |
| Different final pick against the old | 48 of 100 | 48% (38% to 58%) | No |
| Terastallizing later against the old | 113 of 200 | 56.5% (50% to 63%) | Yes |
| New version against Foul Play | 20 of 50 | 40% (28% to 54%) | |

On tournament teams, the new guessing got 60.9% of hidden moves right, up from 58.3%.

## What it means

- Terastallizing later is probably a small gain.
- The new guesses are slightly more accurate, but that is not proven to win more games.
- The result against Foul Play did not change: it was 20 to 30 before, too.

## What it does not show

- **That the changes make no difference against Foul Play.** Fifty battles would miss a small gain.
- **Gains against other opponents.** The first three tests are the bot against itself.
