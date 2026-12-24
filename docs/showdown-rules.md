# Does the bot know Showdown's rules?

Before each choice, the bot plays thousands of short practice battles in its own copy of the game, the
**simulator** (`src/simulator.cpp`). It can only plan well if that copy follows the same rules as the real
Pokémon Showdown. If the copy gets a rule wrong, the bot plans for something that won't happen.

So we check two things:

1. **The rules.** Does a turn in our simulator end the same way as in Showdown?
2. **The reading.** During a battle, Showdown sends messages such as `|-status|p2a: Gliscor|tox`. Does the bot
   know the true position after reading them?

## How we check the rules

Attacks can miss, and damage has a random part. If both games rolled their own dice, they would end differently even with
perfect rules. So for this test the dice are loaded. Both games always roll the same:

- **quiet:** unlikely things don't happen
- **wild:** everything that can happen does (critical hits, burns, flinches)
- **unlucky:** every move that can miss does

Then:

1. `scripts/make_turn_cases.js` builds teams from what people use on the ladder, and plays random moves in the real Showdown.
   For each turn it writes down the position before, both choices, and the position after.
2. `tests/test_turns.cpp` starts from the same position, plays the same choices in our simulator, and compares everything:
   HP, status, boosts, items, PP, weather, hazards, how many turns each effect has left, and which choices are allowed.

Rare moves and items are picked more often than people really use them. That way the test meets them sooner.

## What we found

| | Before | Now |
| --- | --- | --- |
| Turns that end exactly the same, out of 24,050 | 94.3% | 99.6% |
| Positions where every detail was read correctly, out of 7,461 | 46% | 98% |

The basics were already right: which move goes first, priority moves (also Sucker Punch and Prankster), and damage.
These were wrong or missing, for example:

- **Taunt, Encore and Disable** only worked from the next turn. In Showdown they also stop or replace a move that was already chosen.
- **Parting Shot against Defiant:** Kingambit gains 4 Attack stages, not 2, because Defiant answers each lowered stat.
- **U-turn, then Avalanche:** Avalanche is only strong against the Pokémon that hit, not against the one that comes in after U-turn.
- **The end of a turn:** Showdown handles the effects one after another, for both sides each time: first weather, then Wish, then
  Leftovers, then poison, then burn. We did all of one side first. That matters when both are about to faint.
- **Phantom Force, Dig and Fly:** the user can't be hit during the first turn.
- **Abilities and items that did nothing:** Bad Dreams, Poison Puppeteer, Magician, Pickpocket, Download, Trace, Eject Button,
  Eject Pack, Custap Berry, Mirror Herb and more.

In the reading:

- **Regenerator:** the bot remembered the HP a Pokémon had when it left. It now adds the third that Regenerator heals on the bench.
- **Magic Bounce:** a move that was sent back counted as that Pokémon's own turn.
- **Substitute:** paying HP for it counted as being hit. That made the bot expect too much from Rage Fist.
- **Heavy-Duty Boots:** when both sides sent in a new Pokémon at once, the bot sometimes decided that theirs wore boots.
- **Pressure, Toxic, Fake Out, Destiny Bond:** PP, poison counters and "is this its first turn?" were sometimes off by one.
- **Weather and screens:** if they last longer than 5 turns, the bot now knows that they last 8.

## What is still different

All of these are rare in OU, so we left them:

- Tera Stellar's extra power works once for each type. We always give it.
- Block and similar moves that only trap, Imprison, Gravity, Thief, Spite, and what Lunar Dance does to PP.
- Moves that copy others: Transform, Copycat, Metronome. Illusion isn't in this test either.
- Temper Flare after a status move failed. It should be twice as strong.
- Abilities that Skill Swap changed: the simulator swaps them, but the reader doesn't remember it afterwards.

## Try it yourself

You need a built copy of Showdown (see [local-server.md](local-server.md)). This makes 6,000 new turns and checks them:

```bash
node scripts/make_turn_cases.js ~/showdown 6000 1 > turns.jsonl
./build/test_turns . turns.jsonl
```

- `6000` is the number of turns, and `1` is the seed. Another seed gives other teams and other turns.
- `>` saves what a program prints into a file.
- Add `--json` to the second line to see every difference.

For the reading, this plays 100 whole battles:

```bash
node scripts/make_turn_cases.js ~/showdown 100 1 --views > views.jsonl
./build/test_views . views.jsonl
```

Small versions of both run with the other tests (`tests/turns.jsonl`, `tests/views.jsonl`). When Showdown changes a rule,
make new ones and see what differs.
