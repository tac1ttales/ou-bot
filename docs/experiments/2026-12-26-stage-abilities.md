# 2026-12-26: Abilities that work in stages, and the whole Pokédex

The project owner asked three things: does the bot know abilities such as Gulp Missile that work in stages? Does it know Guts and Quick Feet?
And they want it to know every Pokémon, whatever is legal at the moment.

## Setup

- **Our bot:** the version for `next/` db475e5 plus these changes
- **Compared with:** db475e5
- **The real rules:** Pokémon Showdown's own code, playing the same turns with loaded dice ([how](../showdown-rules.md))
- **Situations:** `scripts/ability_cases.js` sets up 46,194 turns on purpose, because these abilities hardly ever appear in normal teams
- **Command to repeat it:** `node scripts/make_turn_cases.js ~/showdown 0 1 --abilities > turns.jsonl`, then `./build/test_turns . turns.jsonl`

## Result: the rules

Turns that end exactly as in the real Showdown. "Before" counts the 42,887 turns with Pokémon, moves and items that the old version knew at all.

| About | Turns | Before | Now |
| --- | --- | --- | --- |
| Guts, Quick Feet, Marvel Scale, Toxic Boost, Poison Heal, Magic Guard | 3,144 | 98.9% | 100% |
| Flare Boost | 702 | 98.1% | 100% |
| Gulp Missile | 1,846 | 70.3% | 99.9% |
| Harvest and Cud Chew | 2,668 | 81.3% | 99.6% |
| Truant | 920 | 63.6% | 100% |
| Dancer | 581 | 43% | 100% |
| Moody | 182 | 16.5% | 100% |
| Everything else in the file | 32,844 | 87.5% | 99.9% |
| **All** | **42,887** | **86.1%** | **99.92%** |

So the bot already knew Guts and Quick Feet well, but not Gulp Missile and other abilities with stages.

Whole random battles:

| | Before | Now |
| --- | --- | --- |
| Full of these abilities, out of 3,342 turns | 90.9% | 99.3% |
| With normal sets, out of 12,002 turns | 99.6% | 99.7% |

## Result: reading the battle messages

| | Before | Now |
| --- | --- | --- |
| The situations above, out of 61,839 positions | 97.6% | 99.8% |
| Random battles full of these abilities, about 20,400 positions | 90.9% | 98.6% |
| Normal random battles, out of 13,776 positions | 99.5% | 99.9% |

"Now" is the stricter test: it also checks the stage, the gender, the forme, our own stats and the item that was used up last.

## Result: playing

Both versions played with the same 20 sample teams and swapped seats, 0.2 seconds per move: **155 won, 155 lost, 2 tied** (50%, probably between 44.5% and 55.5%).
So there is no difference that this match can show. It was planned with 320 battles. The last 8, with a stall team, were left out because those games
took up to 783 turns each. The bot made no choice that Showdown refused. A match where each version brings its own teams wasn't played.

## What changed

- **About 100 abilities** that did nothing before, such as Gulp Missile, Harvest, Cud Chew, Moody, Truant, Dancer, Emergency Exit, Soul-Heart, Hunger Switch, Zen Mode and Schooling.
- **What the bot thinks of a status.** It already knew that Guts, Poison Heal and Magic Guard make a burn or poison harmless. Now it also knows this for Quick Feet, Marvel Scale, Toxic Boost and Flare Boost.
- **Every Pokémon, move and item of the main games:** 1,381 Pokémon and formes (911 before), 864 moves (697) and 591 items (252). `absent` marks what Gen 9 doesn't have.
- **Moves that knock out with one hit**, such as Sheer Cold and Fissure, and moves such as Spite, Purify and Wake-Up Slap.
- **Four mistakes in ordinary battles**, found on the way:
  - Psychic Noise stops a Sitrus Berry from healing. The bot let the berry heal first.
  - After Terastallizing, a weak move of the same type has at least 60 power. The bot left out Stored Power and Power Trip.
  - Flying Press is a Fighting and a Flying move at once.
  - Mold Breaker does not ignore Tablets of Ruin and Vessel of Ruin.

## What it costs

Starting the bot takes about as long as before (0.12 seconds) and 3 MB more memory. Knowing more doesn't make the search slower by itself, but
checking more abilities does: about 6% fewer positions per second. The number jumps around by a few percent from run to run.

## What still differs

- Micle Berry together with Harvest, by one turn. Fling with a berry against Cud Chew.
- Berries that confuse a Pokémon that dislikes the taste (Figy Berry): the bot doesn't note the nature.
- Judgment and Multi-Attack always have their normal type. Flinging a plate is too weak.
- Items and moves from older games are known by name, power and type. Special effects of the rarest ones, such as Me First, are missing.

## What we learned

Most of these abilities are never used in OU, so nobody should expect more wins from them. The reason to know them is different:
what is legal changes, and the bot shouldn't need new code each time.
The useful part for today came from comparing ordinary turns again, which showed the mistakes with Psychic Noise and Stored Power.
