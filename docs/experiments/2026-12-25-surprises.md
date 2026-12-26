# 2026-12-25: Does the bot understand why a move didn't work?

## The lost Hatterene games

We gave the three saved games to the new bot, message by message, without telling it the item.

| Game | First Nuzzle or Psychic Noise without its effect | What the bot says on the next turn |
| --- | --- | --- |
| 1 | turn 2 | probably Covert Cloak (100%) |
| 2 | turn 17 | probably Covert Cloak (100%) |
| 3 | turn 8 | probably Covert Cloak (100%) |

Before, Covert Cloak was 1.5% of its guesses, as on the ladder, and stayed there for the whole game.

Then both versions chose for themselves in game 3, with the memory of the games before it (1.5 s, 2 threads). The number is the win chance of their best choice.

| Turn | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Hatterene's Calm Minds so far | 0 | 1 | 2 | 3 | 4 | 5 | 6 |
| Version that lost | 97% | 97% | 96% | 98% | 97% | 96% | 98% |
| New version | 93% | 85% | 80% | 78% | 57% | 56% | 51% |

The old version didn't see the danger, because it believed in a Choice Scarf. The new one does, and switches to Gholdengo.
In this replay the old version doesn't pick Nuzzle either, so it isn't an exact copy of that evening. The wrong win chance is.

## Better guesses?

1,600 ladder games between people, seen from both sides: 86,554 turns. We looked at every turn where a Pokémon's item was still hidden but showed itself later (10,289 turns).

| | Without | With |
| --- | --- | --- |
| Share of the guesses with the right item | 46.4% | 51.9% |
| Average log score (closer to 0 is better) | -1.48 | -1.34 |

The damage clues were off in both columns, because replays don't show the training of either side. The bot found something surprising on 188 of those turns, and in 9 it had no reason.
Two of those were Zoroark in disguise, which an immune target gives away. An item was ruled out wrongly in 6 cases, 5 of them Booster Energy.

## Items

The bot now knows every item that does something in a Gen 9 OU battle, 41 more than before, such as Blunder Policy, Focus Band and Adrenaline Orb.
Berserk Gene only exists in Generation 2, so it can't appear here. We played turns in the real Showdown and in our simulator,
where 70% of the Pokémon held an item drawn from all of them:

| | Exactly the same |
| --- | --- |
| Before | 19,537 of 19,929 (98.0%) |
| After | 19,902 of 20,036 (99.3%) |
| After, with the usual items | 12,035 of 12,083 (99.6%) |
| Terrains only | 1,403 of 1,410 (99.5%), and none of the differences was about a terrain |

## Does it win more?

300 battles against the version before (`next/` 08ed93c) on a local server: Smogon's sample teams on both sides, 0.2 s per move, one thread,
half of the battles from each seat, opponent memory and known teams off.

| Wins | Losses | Ties | Crashes or refused choices | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| 153 | 146 | 1 | 0 | 51.2% (45.5 to 56.8) |

So there is no proof of a gain, and no sign of a loss. That fits: with common sets, moves nearly always do what they should. The bot noted a surprise only 12 times,
and it moved on from a repeated choice 51 times. We keep it on because of the lost Hatterene games and the better guesses.
The fix for Trick could not show here, because the memory was off.
