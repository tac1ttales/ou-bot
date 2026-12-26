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

## Who touches the ground?

Earthquake, Spikes, terrains and Arena Trap only work on a Pokémon that touches the ground. That sounds simple, but many things
lift a Pokémon up or pull it down, and they can happen at the same time. Random turns rarely meet these mixtures, so
`scripts/ground_cases.js` sets them up on purpose: about 60 situations, each hit by about 24 different moves.

This is what the bot knows:

| Situation | Touches the ground? |
| --- | --- |
| Flying type, Levitate, Air Balloon, Magnet Rise | no |
| Flying type after **Roost** | yes, until the turn ends. It also loses the Flying type for that turn, so Electric, Ice and Rock moves hurt less |
| A Pokémon that is only Flying after Roost | yes, and it counts as Normal for that turn |
| Roost with full HP | it fails, so nothing changes |
| Roost after Terastallizing | it stays what its Tera type says. With Tera Flying, it stays in the air |
| Roost by the slower Pokémon | too late for this turn: Earthquake has already missed |
| **Levitate** against Mold Breaker, or under Neutralizing Gas or Gastro Acid | yes |
| **Air Balloon** after any damaging hit, or after Knock Off | yes. Behind a Substitute the balloon survives |
| Air Balloon under Magic Room, or held by a Pokémon with Klutz | yes: the item does nothing |
| Iron Ball, Ingrain, Smack Down, Thousand Arrows, Gravity | yes, whatever else is going on |

A Flying type that is pulled down is still a Flying type. Earthquake can hit it, but Electric moves still hurt it twice as much. Only Roost takes the type away.

The bot also draws conclusions from silence. Showdown announces an Air Balloon the moment its holder comes in.
So if nothing was said, there is no balloon. In the same way, a Pokémon that was hurt by Earthquake doesn't have Levitate.

The numbers are in [the experiment](experiments/2026-12-25-roost-levitate-balloon.md).

## Abilities that work in stages

Some abilities remember something. After Surf or Dive, **Gulp Missile** leaves a fish in Cramorant's mouth, and whoever hits it gets that
fish thrown at them. With more than half its HP it is a small fish that lowers Defense. With less, it is a Pikachu that paralyzes.
The bot keeps this in one number per Pokémon, `Mon::stage` in `include/state.h`:

| Ability | What the number means |
| --- | --- |
| Gulp Missile | 1 = small fish, 2 = Pikachu, 0 = empty again |
| Hunger Switch (Morpeko) | 1 = Hangry, so Aura Wheel is a Dark move |
| Truant (Slaking) | 1 = it loafs around on its next turn |

Harvest, Pickup and Cud Chew need another memory: which item was used up last (`Mon::lastItem`).

Other abilities look at a status. **Guts** makes attacks 50% stronger, **Quick Feet** does the same for Speed, and **Marvel Scale** for Defense.
The bot plays these effects correctly, and it knows that a burn on such a Pokémon isn't good news for the opponent.

`scripts/ability_cases.js` sets up these situations on purpose. The numbers are in [the experiment](experiments/2026-12-26-stage-abilities.md).

## What does the bot know, and what is legal?

These are two separate questions, so they are in two separate places:

- `data/gen9/` holds **every** Pokémon, move and item of the main games. This only changes when Showdown's own data changes.
  An entry with `absent` doesn't exist in Gen 9, such as Shedinja.
- What is **legal today** and what people use comes from the weekly update.

So when Smogon bans something or allows it again, the bot already knows how it works.

## What is still different

All of these are rare in OU, so we left them:

- With Tera Stellar, a move whose type an ability changed (Pixilate and the like) counts as its old type.
- Imprison, and what Lunar Dance does to PP.
- Micle Berry with Harvest, Judgment with a plate, and a few more of that kind ([list](experiments/2026-12-26-stage-abilities.md#what-still-differs)).
- Moves that copy others: Transform, Copycat, Metronome. Illusion isn't in this test either.
- Temper Flare after a status move failed. It should be twice as strong.
- Twister against a Pokémon that is up in the air with Fly or Bounce: the damage is off by 1 or 2 HP.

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

Add `--ground` to either command for the situations about touching the ground (the number then limits how many turns it plays, so use 30000),
or `--mostly-ground` for random battles full of those moves, abilities and items. `--abilities` and `--mostly-abilities` do the same for rare abilities.

Small versions of both run with the other tests (`tests/turns.jsonl`, `tests/views.jsonl`, `tests/ground_turns.jsonl`, `tests/ground_views.jsonl`, `tests/ability_turns.jsonl`, `tests/ability_views.jsonl`). When Showdown changes a rule,
make new ones and see what differs.
