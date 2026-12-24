# 0004. Which Pokémon Champions format to play

- **Date:** 2026-12-24
- **Status:** Assumed, not confirmed by the project owner

## Situation

The project also wants a Pokémon Champions bot, and Champions is played in more than one format.

## Decision

Work assumes Champions OU on Pokémon Showdown (`gen9championsou`), which is 6v6 singles. It shares one core with the Gen 9 OU bot, and the differences live in [`include/rules.h`](../../include/rules.h).

## Options we turned down

- **VGC doubles**, the official tournament style. Each side has two Pokémon out at once, so it would need a different search. It is still possible if that is the format wanted.
- **The official Switch and mobile game.** No supported way for a program to connect to it was found, and its terms could not be checked.

## What this costs us

The shared simulator has to handle Mega Evolution as well as Terastallization, and must read its numbers from the rules instead of assuming Gen 9.
