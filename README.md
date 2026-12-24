# ou-bot

ou-bot is a Pokémon bot, written in C++, that plays Gen 9 OU singles battles on Pokémon Showdown. It also plays Champions OU. The long-term goal is the top of the OU ladder.

It searches ahead with Monte Carlo tree search, guesses what it can't see about the other team, and builds its own teams from what people are playing. On each turn it picks the choice that wins most often in its own simulations. Local play needs no third-party libraries, and the public server only needs OpenSSL, for encryption. The JSON reader, the WebSocket connection, the damage maths and the battle simulator are all in `src/`.

Every decision and result is recorded, including the ones that don't work out.

> **Status: early development.** The bot plays full battles on a local server. It has not played on the public ladder.

## Where things stand

| Part | Status |
| --- | --- |
| Research on existing bots | First pass done, see [existing bots](docs/research/existing-bots.md) |
| C++ bot that finishes local OU battles | Done |
| Win rates against simple bots | Done |
| Battles against Foul Play, a strong open bot | Behind so far: 20 won and 30 lost against its usual setup |
| Builds its own strong and wacky teams | Done, see [team building](docs/meta-teams.md) |
| Remembers opponents between games | Done, see [opponent memory](docs/memory.md) |
| Suggests moves for a game you play yourself | Done, not tried on public Showdown, see [the advisor](docs/advisor.md) |
| Pokémon Champions bot | Plays full local battles in [Champions OU](docs/champions-ou.md) |
| Public ladder | [Ready to try](docs/ladder.md), once the bot account is registered |

The full plan is in the [roadmap](docs/roadmap.md).

## Results

All battles were on a local server, and no choice was refused.

| Format | Opponent | Won | Lost | Measured in |
| --- | --- | --- | --- | --- |
| Gen 9 OU | Foul Play, a strong search bot | 20 | 30 | [Rematch](docs/experiments/2026-12-24-foul-play-rematch.md) |
| Gen 9 OU | Foul Play again, after improving the guesses and Terastallizing later | 20 | 30 | [Two changes](docs/experiments/2026-12-24-guessing-and-tera.md) |
| Gen 9 OU | Foul Play without its own set collection | 23 | 27 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Gen 9 OU | SimpleHeuristicsPlayer from poke-env | 38 | 2 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Gen 9 OU | Always the strongest hit | 40 | 0 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Gen 9 OU | Random choices | 40 | 0 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Champions OU | Always the strongest attack, random teams | 90 | 10 | [Champions](docs/experiments/2026-12-24-champions-baselines.md) |
| Champions OU | Always the strongest attack, our Latios team | 39 | 1 | [Champions](docs/experiments/2026-12-24-champions-baselines.md) |
| Champions OU | Random choices | 40 | 0 | [Champions](docs/experiments/2026-12-24-champions-baselines.md) |

Foul Play is probably ahead, but matches of 50 battles can't settle it. The other opponents are weak. None of this shows how the bot does against people.

These battles used fixed or random teams. In a separate test the same bot played both sides, so only the teams differed. The teams it builds itself [won 117 of 200](docs/experiments/2026-12-24-built-teams.md) against Smogon's sample teams, but it practises against those same teams, so expect less elsewhere.

A result is added here only when it has an entry in [experiments](docs/experiments/README.md) that says how it was measured.

## Build and run

You need a C++20 compiler, CMake, and a local Showdown server.
[docs/local-server.md](docs/local-server.md) explains both from zero, for Windows with WSL.

```
cmake -S . -B build
cmake --build build -j4
cd build && ctest && cd ..                                # tests, a few seconds

./build/oubot arena --games 10 --logs logs                # against a simple bot
./build/oubot arena --vs search --games 100 --parallel 5 --threads 1 --ms 300 --logs data1
./build/oubot accept                                      # play it yourself in a browser
./build/oubot accept --style wacky                        # with odd teams: strong, wacky or mix
./build/oubot ladder --games 3                             # rated games, local unless you say otherwise
./build/advisor                                           # move advice from pasted battle text
./build/metatool report                                   # what people play right now
node scripts/make_replay.js replay.html logs/*.log        # watch saved battles
```

ou-bot builds its own teams from recent Smogon statistics when it starts, which can take a
minute or two. Add `--team teams/balance.txt` to skip that and use a fixed team.

`./build/oubot` without a command lists every option. The code also builds for Windows
with MinGW, but that version has not been run yet.

## How one decision is made

1. `client.cpp` receives messages from the server and hands them to `battle_room.cpp`.
2. `battle_view.cpp` keeps track of everything seen so far.
3. `set_predictor.cpp` fills the gaps: for each hidden Pokémon it draws a likely set that
   fits what was revealed. This gives several complete "worlds".
4. `search.cpp` plays thousands of possible futures in each world, using `simulator.cpp`
   and `damage.cpp`, and favours choices that keep working out.
5. `battle_room.cpp` sends the choice that got the most attention.

## The code

| File | What it does |
| --- | --- |
| `include/state.h` | what a battle looks like in memory |
| `src/json.cpp`, `src/dex.cpp` | load species, moves and items from `data/` |
| `include/rules.h` | what differs between formats |
| `src/damage.cpp` | how much a move does |
| `src/simulator.cpp` | plays one turn |
| `src/search.cpp` | looks ahead and compares choices |
| `src/set_predictor.cpp` | guesses hidden sets, makes random teams |
| `src/battle_view.cpp` | follows a real battle from its log |
| `src/bots.cpp` | the three players: search, maxdamage, random |
| `src/connection.cpp`, `src/websocket.cpp` | the connection to the server, encrypted or not |
| `src/battle_room.cpp` | follows one battle and asks the bot for decisions |
| `src/client.cpp` | logs in, handles challenges, searches the ladder |
| `src/login.cpp` | signs in to the public server |
| `src/game_data.cpp` | saves finished battles as data |
| `src/meta.cpp`, `src/teambuilder.cpp`, `src/own_teams.cpp` | read what people play and build teams for it |
| `src/opponent_memory.cpp` | remembers opponents and recognizes teams |
| `src/log_reader.cpp`, `src/advisor.cpp` | suggests moves for a battle you play yourself |
| `src/teams.cpp`, `src/main.cpp` | team files and the command line |

## Known limits

- Hidden sets are guessed from ladder statistics and published sets, mixed. It gets hidden
  moves, items and Tera types right more often than Showdown's Battle Factory sets alone (moves
  60.9% instead of 58.3% on tournament teams). In 200 games between the two versions it won 106,
  which is too close to call.
- Random opponents (`--team random`) use Battle Factory sets, which are weaker than real teams.
- The simulator is simplified. Rare abilities and moves are missing or approximate.
- Damage taken is not yet used to narrow down the opponent's set.
- In the lost battles against Foul Play it often terastallized in the first turns for little gain.
  Saving it now counts for more in the formula, and that version won 113 of 200 games against
  the old one (56.5%, likely range 50 to 63%).
- How good a position is comes from a hand-made formula, not from learning.

## Finding your way around

| Document | What it answers |
| --- | --- |
| [Roadmap](docs/roadmap.md) | What comes next, and how do we know a step is done? |
| [Devlog](docs/devlog/README.md) | What happened, and when? |
| [Decisions](docs/decisions/README.md) | Why was it built this way? |
| [Experiments](docs/experiments/README.md) | How strong is it, and how was that measured? |
| [Research](docs/research/existing-bots.md) | How do other bots do it? |
| [Local server](docs/local-server.md) | How do I run it on my own computer and watch it? |
| [Rated games](docs/ladder.md) | How do I register the bot and play on the ladder? |
| [Playing Foul Play](docs/foul-play.md) | How do I set up the strongest opponent? |
| [Team building](docs/meta-teams.md) | How does it build its own teams? |
| [Opponent memory](docs/memory.md) | What does it remember about players, and does that help? |
| [The advisor](docs/advisor.md) | How do I get move suggestions, and when may I use them? |
| [Champions OU](docs/champions-ou.md) | How does Champions differ from Gen 9 OU? |
| [Repository layout](docs/layout.md) | Where does a file go? |
| [Changelog](CHANGELOG.md) | What changed in each version? |

## Playing fair

Showdown allows bots on the public ladder only if they are registered. This program only connects to a local server unless you run `ladder --public yes`, and that refuses to start until you confirm that the bot is registered under [Smogon's bot policy](https://www.smogon.com/forums/threads/initial-policy-on-bots.3789528/).

The [advisor](docs/advisor.md) is for unrated games against a friend who knows about it and agrees. It is never for the ladder, tournaments or strangers. It only reads text that you paste, and has no connection to Showdown.

## Credits

Built with help from Claude, Anthropic's AI assistant. The bots and papers this project learns from are credited in the [research notes](docs/research/existing-bots.md).

- Species, moves, items and Gen 9 sets are exported from [Pokémon Showdown](https://github.com/smogon/pokemon-showdown) (MIT).
- Damage is tested against [Smogon's damage calculator](https://github.com/smogon/damage-calc) (MIT).
- The tournament teams come from public Showdown replays and Smogon's forums.
- The usage statistics, the Champions sets and Smogon's sample teams come from [pkmn/smogon](https://github.com/pkmn/smogon) (MIT). So does the sample Champions team, "AoA Mega Latios Offense" by clt125 and ultraman1.

This is an unofficial fan project. It is not affiliated with Nintendo, Game Freak, The Pokémon Company, Smogon or Pokémon Showdown.
