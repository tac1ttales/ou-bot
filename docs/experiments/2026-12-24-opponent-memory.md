# 2026-12-24: Does remembering opponents win more games?

## Setup

- **Both sides:** our search bot, 0.1 seconds per choice
- **Battles:** the same 150 pairings of teams, played once for each version of the bot
- **Format:** Gen 9 OU on a local Showdown server
- **Hardware:** not recorded

## Result

| What the bot had | Won | Win rate |
| --- | --- | --- |
| No memory | 82 of 150 | 55% |
| The opponent's team recognized as somebody else's | 76 of 150 | 51% |
| One earlier game against this opponent | 72 of 150 | 48% |
| The same, and choosing its own team for this opponent | 91 of 150 | 61% |

Each number can be off by about 8 points either way.

A separate idea was to vary the bot's moves so that it is harder to predict. The first version won 44 of 100 against the normal bot and a milder one scored 93.5 of 200, so this stays switched off.

## What it means

- Remembering the opponent's sets after one game shows no gain yet.
- Choosing a team for the opponent looks useful, but the gain could be anything from -1 to 19 points.
- Varying the moves did not help.

## What it does not show

- **What happens after many games against the same person.** That is where memory should help most, and nobody has tested it.
- **What happens when opponents change teams.** These opponents always brought the same team again.

[How the memory works](../memory.md) also has the tests of how well it guesses sets.

## Follow-up the same day

A second test used 200 pairings and 0.06 seconds per choice. A tie counts as half a win.

| What the opponent brought | With memory | Without memory |
| --- | --- | --- |
| The same team again | 116.5 of 200 | 102 of 200 |
| The same six Pokémon, two with another set | 115.5 of 200 | 109 of 200 |
| Together | 232 of 400 | 211 of 400 |

This time memory pointed the right way, but it could still be luck. Choosing a team for the opponent as well won 113.5 of 200, no more than memory alone, so the 91 of 150 above was probably luck. Memory stays on.
