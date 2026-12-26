# 2026-12-25: Does the bot know who touches the ground?

The project owner asked whether the bot knows that a Flying type loses that type for the turn when it uses Roost, and what about
Levitate and Air Balloon. The basics were already there. This experiment looks for the edge cases.

## Setup

- **Our bot:** the version for `next/` 58c6b80 plus these fixes
- **Compared with:** the same code without them
- **The real rules:** Pokémon Showdown's own code, playing the same turns with loaded dice ([how](../showdown-rules.md))
- **Situations:** `scripts/ground_cases.js` sets up 21,442 turns on purpose. A mixture such as "Air Balloon, then Smack Down, then Magnet Rise" hardly ever comes up in random turns
- **Command to repeat it:** `node scripts/make_turn_cases.js ~/showdown 30000 1 --ground > turns.jsonl`, then `./build/test_turns . turns.jsonl`

## Result

Turns that end exactly as in the real Showdown:

| About | Turns | Before | Now |
| --- | --- | --- | --- |
| Roost | 9,432 | 97.5% | 100% |
| Levitate | 342 | 100% | 100% |
| Magnet Rise | 245 | 100% | 100% |
| Air Balloon | 1,635 | 94.4% | 100% |
| Entry hazards such as Spikes | 952 | 98.1% | 100% |
| Neutralizing Gas | 988 | 97.6% | 100% |
| Smack Down and Ingrain | 1,601 | 90.8% | 100% |
| Iron Ball | 1,056 | 88.3% | 100% |
| Fly, Dig, Bounce and the like | 240 | 87.5% | 99.2% |
| Magic Room | 1,380 | 84.9% | 100% |
| Moves that change an ability or a type | 856 | 69.2% | 100% |
| Gravity | 1,930 | 24.6% | 100% |
| Everything else | 785 | 97.5% | 100% |
| **All** | **21,442** | **88%** | **99.99%** |

Each turn is counted once, under its rarest ingredient. So "Levitate under Gravity" is under Gravity.
Most of the 233 wrong Roost turns were against Gravity or Soak. Without those two, 99.6% were right before.
The two turns that still differ are Twister against a Pokémon in the middle of Bounce, where the damage is off by 1 or 2 HP.

Whole random battles, where these moves, abilities and items were much more common than people play them:

| | Before | Now |
| --- | --- | --- |
| Turns that end exactly the same, out of 10,036 | 87% | 99.8% |
| The same with normal sets, out of 10,057 | 99.3% | 99.65% |

Reading the battle messages:

| | Before | Now |
| --- | --- | --- |
| Positions from the situations above, out of 29,041 | 98.8% | 99.97% |
| Positions from normal random battles, out of 2,729 | 92.9% | 99.7% |

"Before" is a little too kind in the first row, because the old version had no place to write down Gravity or Magic Room, so that part couldn't be compared.
The 10 positions that still count as wrong were recorded before the test wrote down Tera Stellar's used-up types. The bot reads them correctly.

## What was wrong

- **Roost on a Pokémon that is only Flying**, such as Tornadus. For the rest of the turn it is a Normal type. The bot thought it had no type, so Fighting moves looked too weak, and Shadow Ball seemed to hit.
- **Air Balloon** was fine in the usual cases. It should do nothing for a Pokémon with Klutz, and it should also pop when Future Sight or a hit on Mimikyu's Disguise lands.
- **Gravity, Magic Room and Gastro Acid** did nothing in the bot's practice battles.
- **Iron Ball on a Flying type:** Earthquake does normal damage then, whatever the second type is.
- **Magnet Rise** fails after Smack Down or Ingrain, and under Gravity.
- **Mold Breaker** also ignores Levitate when Dragon Tail drags a Pokémon onto Spikes.

The test also caught two mistakes that have nothing to do with the ground. The newest version thought that a Pokémon
still held its Sitrus Berry or terrain seed after using it. And it thought Outrage went on after Protect had stopped it.

## Does it win more?

320 battles on a local server against the same code without the fixes: Smogon's 20 sample teams, the same team on both sides,
half of the battles from each seat, 0.2 s per move, one thread, opponent memory off.

| Wins | Losses | Ties | Refused choices | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| 170 | 148 | 2 | 0 | 53.4% (48.0 to 58.8) |

A little ahead, but an even match could end like this too. So a gain isn't proven, and there is no sign of a loss.
The bot looks at about 4% fewer positions per choice, partly because it now follows more rules.

## What it does not show

- Gravity, Magic Room, Iron Ball and Gastro Acid are hardly ever used in OU. Roost, Air Balloon and Levitate are common, and there the bot was already right most of the time. So nobody should expect many more wins.
- The situations come from a list that we wrote. A mixture nobody thought of can still be wrong. The random battles are there to find those.
- Double battles were not looked at. The bot doesn't play them.
