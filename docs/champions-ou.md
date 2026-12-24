# Champions OU rules

This is Showdown's 6v6 singles format for Pokémon Champions. [Why this format](decisions/0004-champions-format.md).

What the bot needs to know to play `gen9championsou` instead of `gen9ou`.
The client, battle tracker, simulator and search will be shared with the OU bot. They are
not in this repository yet, but a development version already
[plays complete Champions battles](experiments/2026-12-24-champions-baselines.md) locally.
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

## Files

- [`include/rules.h`](../include/rules.h): the differences above, as one `Rules` value per format.
- [`tests/test_rules.cpp`](../tests/test_rules.cpp): compares `rules.h` with Showdown's own answers.
- [`tests/rules_fixture.txt`](../tests/rules_fixture.txt): those answers. Rebuild them with
  `node scripts/make_rules_fixture.js <built pokemon-showdown> tests/rules_fixture.txt`
  (takes a bit over a minute).
- [`teams/champions_ou.txt`](../teams/champions_ou.txt): a sample team, "AoA Mega Latios Offense" by clt125
  and ultraman1, taken from the [pkmn/smogon](https://github.com/pkmn/smogon) data repository (MIT). Showdown's team
  checker accepts it. The "EVs" line holds stat points in this format.

## Run the test

    g++ -std=c++20 -Wall -Wextra -Iinclude tests/test_rules.cpp -o test_rules
    ./test_rules tests/rules_fixture.txt
