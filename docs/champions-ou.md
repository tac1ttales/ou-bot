# Champions OU

How the bot plays `gen9championsou`, and how that differs from `gen9ou`.
Both formats use the same program: client, battle tracker, simulator and search.
Checked against Pokemon Showdown's source of 23 December 2026 (Regulation M-D).

| | Gen 9 OU | Champions OU |
|---|---|---|
| Level | 100 | 50 |
| Training | 252 EVs per stat, 510 total, plus IVs | 32 stat points per stat, 66 total, no IVs |
| Once per battle | Terastallize | Mega Evolve (needs the matching stone) |
| Same item twice on a team | allowed | not allowed |
| Heavy-Duty Boots, Eviolite, Loaded Dice | allowed | not in the game |
| Full paralysis | 25% | 12.5% |
| Sleep | 1, 2 or 3 turns lost | 1 turn (1/3) or 2 turns (2/3) lost |
| Freeze | 20% to thaw each turn, no limit | 25%, always thawed by the 3rd turn |
| Move PP | base x 1.6 | base capped at 20, then (base / 5 + 1) x 4 |
| Opponent HP shown | percent, rounded up | percent, rounded down, sometimes with a colour letter (`50/100y`) |

68 of the 525 usable moves also have different power, accuracy, type or PP, and
others have different effects. That data comes from Showdown's `champions` mod.

## Build, test and play

    cmake -B build && cmake --build build
    ctest --test-dir build
    ./build/oubot arena --format gen9championsou --bot search --vs maxdamage --team teams/champions_latios.txt --games 20

The last command needs a Pokemon Showdown server running on the same computer,
started with `node pokemon-showdown start --no-security`. It must be
the current version from GitHub: the npm version 0.11.11 refuses some Champions
items. See [local-server.md](local-server.md).

## Where the Champions parts are

- `include/rules.h`: the rule differences above, one `Rules` value per format.
- `src/simulator.cpp`: `changeForme` and `useGimmick` do Mega Evolution. The same
  function switches Aegislash between its two stances.
- `src/damage.cpp`: Mega Sol, Dragonize, Fairy Aura, Fire Mane, Aura Guard and
  Piercing Drill, and the level 50 damage factor.
- `data/champions/`: species, moves and items from Showdown, and `sets.json`,
  the guesses for what an opponent may be carrying. Half of the weight goes to
  Smogon's published sets and half to ladder statistics, both from
  github.com/pkmn/smogon (MIT licence).
- `teams/champions_latios.txt`: "AoA Mega Latios Offense" by clt125 and
  ultraman1, from the same repository. The "EVs" line holds stat points.

## What was checked

- Rules: 6,191 cases against Showdown's simulator, all equal.
- Damage: 6,000 random attacks against Showdown's simulator, lowest and highest
  roll, all equal. The cases leave out critical hits, moves that depend on
  earlier turns, two-turn moves, fixed damage, and some abilities and items
  (listed in `scripts/make_champions_damage_cases.js`).
- Simulator: 5,000 random battles all finish, and tests cover Mega Evolution,
  Mega Sol, Aegislash and King's Shield.

Battles on a local server, 0.2 seconds of thinking per move, 0 illegal choices:

| Bot | Opponent | Teams | Result |
|---|---|---|---|
| search | strongest attack each turn | random for both | 90 of 100 won |
| search | strongest attack each turn | Latios team against random | 39 of 40 won |
| search | random choices | random for both | 40 of 40 won |

Both opponents are weak. The attacking bot never Mega Evolves and never switches
by choice, so these numbers say nothing yet about play against people.

## What it learned

The bot has its own numbers for Champions, and uses them without any option:

- `data/weights/gen9championsou.txt`: how much each fact about a position is worth, from 25,000 games
  against itself. `can_terastallize` stands for "can still Mega Evolve" here.
- `data/human/gen9championsou/human_model.txt`: what people do, from 9,006 public replays. It
  tells the search where to look first.
- `data/meta/gen9championsou/tournament.json`: teams of players rated 1400 or higher.
- The [long-term plan](game-plan.md) counts a Pokemon that can still Mega Evolve as if it had.
- `teams/pool/gen9championsou`: its own teams, which it plays with by default. Against freshly built ones they
  won 209 and lost 191, so they are about as strong.

Against the version without all this it won 331 games, lost 207 and tied 2 on the local server
([experiment](experiments/2026-12-24-champions-training.md)). `bash scripts/weekly.sh gen9championsou` brings
in new replays.

## Not modelled in the look-ahead

Imposter, Illusion, Innards Out, Unnerve and Leppa Berry.
The bot can still meet them in battle, but it does not plan for them.

## Rebuild the data

    node scripts/export_data.js <built pokemon-showdown> champions data/champions
    node scripts/make_champions_sets.js <pkmn/smogon data/sets/championsou.json> <data/stats/gen9championsou.json>
    node scripts/make_champions_damage_cases.js <built pokemon-showdown> 6000
