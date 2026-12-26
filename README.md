# ou-bot

ou-bot is a Pokémon bot, written in C++, that plays Gen 9 OU singles battles on Pokémon Showdown. It also plays Champions OU. The long-term goal is the top of the OU ladder.

It searches ahead with Monte Carlo tree search, guesses what it can't see about the other team, and builds its own teams from what people are playing. On each turn it picks the choice that wins most often in its own simulations. It judges positions with numbers it learned from its own games, follows a long-term plan, first tries what strong players would do, and looks for moves that reveal the opponent's sets. Local play needs no third-party libraries, and the public server only needs OpenSSL, for encryption. The JSON reader, the WebSocket connection, the damage maths and the battle simulator are all in `src/`.

Every decision and result is recorded, including the ones that don't work out.

> **Status: early development.** The bot plays full battles on a local server and rated games on the public ladder.

## Where things stand

| Part | Status |
| --- | --- |
| Research on existing bots | First pass done, see [existing bots](docs/research/existing-bots.md) |
| C++ bot that finishes local OU battles | Done |
| Win rates against simple bots | Done |
| Public ladder | Version 2026-12-25.1: [138 won, 37 lost](docs/experiments/2026-12-25-ladder-by-version.md) in its saved games. Highest rating so far: 1894 |
| Its own teams | Six well-practiced [master teams](docs/masters.md), and a pool that it [improves by itself](docs/meta-teams.md#teams-that-get-better-the-pool), with original teams in it |
| Battles against Foul Play, a strong open bot | Ahead: 79 won and 21 lost with the newest version tested |
| Battles against Kakuna, a large neural network | Ahead: 72 won and 28 lost with the newest version tested |
| Runs by itself: plays, studies, tests and reports | [Works](docs/run.md). Whether it gets stronger that way isn't measured yet |
| Learns from its own games | Done, see [training](docs/training.md) |
| Learns from battles between people | Done, see [human replays](docs/human-replays.md) |
| Small neural network | Built, but off: it did [no better against Foul Play](docs/experiments/2026-12-25-network-rounds.md), twice |
| Builds its own strong and wacky teams | Done, see [team building](docs/meta-teams.md) |
| Remembers opponents between games | Done, see [opponent memory](docs/memory.md) |
| Suggests moves for a game you play yourself | Done, not tried on public Showdown, see [the advisor](docs/advisor.md) |
| Predicts the opponent's next move | Built, but off during [a trial on the ladder](docs/predicting-opponents.md#the-real-test-a-trial-on-the-ladder) |
| Pokémon Champions bot | Plays full local battles in [Champions OU](docs/champions-ou.md), with [its own training](docs/experiments/2026-12-24-champions-training.md) |

The full plan is in the [roadmap](docs/roadmap.md).

## Results

All battles were on a local server, and no choice was refused.

| Format | Opponent | Won | Lost | Measured in |
| --- | --- | --- | --- | --- |
| Gen 9 OU | **Foul Play, a strong search bot** | **79** | **21** | [Network rounds, the match without networks](docs/experiments/2026-12-25-network-rounds.md) |
| Gen 9 OU | Foul Play, with the version of December 24 | 71 | 29 | [Complete version](docs/experiments/2026-12-24-complete-version.md) |
| Gen 9 OU | Foul Play, with that morning's version | 67 | 33 | [First win](docs/experiments/2026-12-24-foul-play-final.md) |
| Gen 9 OU | **Kakuna, a neural network from the Metamon project** | **72** | **28** | [Kakuna](docs/experiments/2026-12-24-kakuna.md) |
| Gen 9 OU | Foul Play, with the first learned numbers | 76 | 74 | [Learning from its own games](docs/experiments/2026-12-24-self-play-learning.md) |
| Gen 9 OU | Foul Play, before learning, two matches | 40 | 60 | [Rematch](docs/experiments/2026-12-24-foul-play-rematch.md), [two changes](docs/experiments/2026-12-24-guessing-and-tera.md) |
| Gen 9 OU | Foul Play without its own set collection, before learning | 23 | 27 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Gen 9 OU | SimpleHeuristicsPlayer from poke-env | 38 | 2 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Gen 9 OU | Always the strongest hit | 40 | 0 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Gen 9 OU | Random choices | 40 | 0 | [First batches](docs/experiments/2026-12-24-gen9-ou-first-batches.md) |
| Champions OU | Always the strongest attack, random teams | 90 | 10 | [Champions](docs/experiments/2026-12-24-champions-baselines.md) |
| Champions OU | Always the strongest attack, our Latios team | 39 | 1 | [Champions](docs/experiments/2026-12-24-champions-baselines.md) |
| Champions OU | Random choices | 40 | 0 | [Champions](docs/experiments/2026-12-24-champions-baselines.md) |

The bot is ahead of Foul Play: a version from December 25 won 79%, with a likely range (95%) of 70% to 86%. The versions of the day before won 67% and 71%, so it probably got better, but that isn't certain. New versions are compared with the one before: 2026-12-25.1 [won 126 and lost 74](docs/experiments/2026-12-25-completed-version.md) with its own teams, and 2026-12-25.2 [won 143 and lost 108](docs/experiments/2026-12-25-second-update.md). With the same teams on both sides, both were about even. The two newest, 2026-12-26.1 and 2026-12-26.2, are [not proven stronger](docs/experiments/2026-12-26-unseen-teams.md) than the versions before them. They can do more by themselves. Both bots had 0.3 seconds, but Foul Play gets that for each guess at our sets. Against Kakuna it won 72%, with a likely range of 62% to 80%. An earlier version won 69%, so that is about the same. The results against the weaker bots, and all the Champions ones, come from versions before learning. These battles don't show how the bot does against people. For that, see the [ladder games](docs/experiments/2026-12-25-ladder-by-version.md).

These battles used fixed or random teams. In a separate test the same bot played both sides, so only the teams differed. The teams it builds itself [won 117 of 200](docs/experiments/2026-12-24-built-teams.md) against Smogon's sample teams, but it practises against those same teams, so expect less elsewhere.

A result is added here only when it has an entry in [experiments](docs/experiments/README.md) that says how it was measured.

## Build and run

You need a C++20 compiler, CMake, and a local Showdown server.
[docs/local-server.md](docs/local-server.md) explains both from zero, for Windows with WSL.

```
cmake -S . -B build
cmake --build build -j4
cd build && ctest && cd ..                                # tests, a few seconds
./scripts/build_fast.sh                                   # optional: a build that thinks about a third faster

./build/oubot arena --games 10 --logs logs                # against a simple bot
./build/oubot arena --vs search --games 100 --parallel 5 --threads 1 --ms 300 --logs data1
./build/oubot accept                                      # play it yourself in a browser
./build/oubot accept --style wacky                        # build odd teams and play with those
./build/oubot grow                                        # improve its own teams, see docs/meta-teams.md
./build/oubot masters                                     # test and practice its master teams, see docs/masters.md
./build/oubot run                                         # do everything by itself, see docs/run.md
./build/oubot train                                       # play nonstop and improve, see docs/training.md
./build/advisor                                           # move advice for a battle you play yourself
./build/oubot ladder --games 3                             # rated games, local unless you say otherwise
./build/metatool report                                   # what people play right now
node scripts/make_replay.js replay.html logs/*.log        # watch saved battles
```

In Gen 9 OU, ou-bot plays its [master teams](docs/masters.md), which it has practiced a lot. `--team teams/pool/gen9ou`
plays [its own pool of teams](docs/meta-teams.md#teams-that-get-better-the-pool) instead. With `--team build`, it builds new teams from last month's Smogon statistics when it
starts, which can take a minute or two. `--team teams/balance.txt` uses a fixed team.

`./build/oubot` without a command lists every option. The code also builds for Windows
with MinGW, but that version has not been run yet.

Against people and other bots it thinks 3 seconds per choice, or 8 on the ladder with one game at a
time, and uses half of the processor. `--ms 5000` changes that to 5 seconds. The battle clock always comes first.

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
| `src/evaluation.cpp` | judges a position: who is ahead, and by how much |
| `src/game_plan.cpp` | the long-term plan: who can win late, and what is in the way; see [docs/game-plan.md](docs/game-plan.md) |
| `src/replay_reader.cpp`, `src/human_model.cpp`, `src/learn.cpp`, `src/mistakes.cpp` | learn from battles between people; see [docs/human-replays.md](docs/human-replays.md) |
| `src/search.cpp` | looks ahead and compares choices; see [docs/secrets.md](docs/secrets.md) for scouting |
| `include/settings.h` | the settings it plays with |
| `src/pace.cpp` | thinking time and the battle clock |
| `src/set_predictor.cpp` | guesses hidden sets, makes random teams |
| `src/damage_clues.cpp` | checks guessed sets against the damage seen so far |
| `src/outcome_clues.cpp`, `src/surprises.cpp` | notice when a move does something unexpected, and look for the reason; see [docs/surprises.md](docs/surprises.md) |
| `src/disguise.cpp` | notices a disguised Zoroark; see [docs/disguise.md](docs/disguise.md) |
| `src/tera_types.cpp` | which types people really Terastallize into; see [docs/tera.md](docs/tera.md) |
| `src/battle_view.cpp` | follows a real battle from its log |
| `src/bots.cpp` | the three players: search, maxdamage, random |
| `src/connection.cpp`, `src/websocket.cpp` | the connection to the server, encrypted or not |
| `src/battle_room.cpp` | follows one battle and asks the bot for decisions |
| `src/client.cpp` | logs in, handles challenges, searches the ladder |
| `src/login.cpp` | signs in to the public server |
| `src/running_games.cpp` | remembers running ladder games, to go back to them after a stop |
| `src/click_delay.cpp`, `src/live_settings.cpp` | how long to wait before clicking in public games, and changing that while it plays |
| `src/watcher.cpp` | saves public games of strong players to learn from |
| `src/game_data.cpp` | saves finished battles as data |
| `src/play_reader.cpp`, `src/skill.cpp` | judges how well the opponent plays; see [docs/skill.md](docs/skill.md) |
| `src/opponent_memory.cpp` | remembers opponents and recognizes teams; see [docs/memory.md](docs/memory.md) |
| `src/meta.cpp`, `src/teambuilder.cpp`, `src/own_teams.cpp` | reads what people play and builds teams for it |
| `src/playstyle.cpp`, `src/style_stats.cpp` | names the playstyle of a team, and counts what people play |
| `src/frameworks.cpp`, `src/framework_learner.cpp` | reads the plan of the opponent's whole team, and learns those plans from battles between people |
| `src/style_facts.cpp` | what weather, terrain and other team styles are worth; see [docs/team-styles.md](docs/team-styles.md) |
| `src/luck.cpp`, `src/circles.cpp` | safer moves (off), and leaving circles when ahead; see [docs/luck.md](docs/luck.md) |
| `src/themes.cpp`, `src/legal.cpp` | the themes a team can be built around, and what is allowed right now |
| `src/team_pool.cpp` | keeps the bot's own teams and improves them |
| `src/log_reader.cpp`, `src/advisor.cpp` | suggests moves for a battle you play yourself; see [docs/advisor.md](docs/advisor.md) |
| `src/manager.cpp`, `src/process.cpp`, `src/exam.cpp`, `src/versions.cpp`, `src/ladder_stats.cpp` | the bot that runs itself: its day, its exams, and undoing changes; see [docs/run.md](docs/run.md) |
| `src/trainer.cpp` | plays nonstop to find better numbers for `evaluation.cpp`; see [docs/training.md](docs/training.md) |
| `src/network.cpp`, `src/network_trainer.cpp`, `src/fog.cpp` | a small neural network that can judge positions instead; off, see [docs/network.md](docs/network.md) |
| `src/masters.cpp`, `src/judge.cpp` | tests the master teams, keeps them up to date, and picks which one plays; see [docs/masters.md](docs/masters.md) |
| `src/synergy.cpp` | the rules for six Pokémon that fit together |
| `src/reply_model.cpp`, `src/habit_model.cpp`, `src/expectation.cpp`, `src/regulars.cpp` | predict what the opponent will do now; off, see [docs/predicting-opponents.md](docs/predicting-opponents.md) |
| `src/mastery.cpp`, `src/lessons.cpp` | extra knowledge about practiced teams, used for the master teams, and lessons from losses (off); see [docs/mastery.md](docs/mastery.md) |
| `src/teams.cpp`, `src/main.cpp` | team files and the command line |

[docs/design.md](docs/design.md) shows how the parts fit together, and which ones are switched on and why.

## Known limits

- Hidden sets are guessed from ladder statistics and published sets, mixed. It gets hidden
  moves, items and Tera types right more often than Showdown's Battle Factory sets alone (moves
  60.9% instead of 58.3% on tournament teams). In 200 games between the two versions it won 106,
  which is too close to call.
- Random opponents (`--team random`) use Battle Factory sets, which are weaker than real teams.
- The simulator is simplified. In a test, [99.6% of turns](docs/showdown-rules.md) ended exactly as on Showdown. Some special effects of rare moves and items are missing.
- Stall teams are its hardest opponents. It won [16.5 of 31 games](docs/experiments/2026-12-26-unseen-teams.md) against them, and 118 of 159 against other teams it had never seen, and 11 of 35 in the latest test.
- The networks that predict opponents [aren't in this repository](docs/predicting-opponents.md#do-more-battles-help). You can make your own.
- It can be too sure of winning near the end of a battle. It lost 3 of the 15 ladder games in which it
  [said 95% or more](docs/experiments/2026-12-24-first-ladder-games.md#why-were-seven-games-lost) at least four turns before the end.
- How good a position is comes from a formula with about 50 numbers. The numbers are learned from
  self-play, but a person chose what the formula looks at.

## Finding your way around

| Document | What it answers |
| --- | --- |
| [Every idea and how it did](docs/ideas.md) | What helped, and what didn't? |
| [Roadmap](docs/roadmap.md) | What comes next, and how do we know a step is done? |
| [Devlog](docs/devlog/README.md) | What happened, and when? |
| [Decisions](docs/decisions/README.md) | Why was it built this way? |
| [Experiments](docs/experiments/README.md) | How strong is it, and how was that measured? |
| [Research](docs/research/existing-bots.md) | How do other bots do it? |
| [Local server](docs/local-server.md) | How do I run it on my own computer and watch it? |
| [Rated games](docs/ladder.md) | How do I register the bot and play on the ladder? |
| [Design](docs/design.md) | How do the parts fit together, and which are on? |
| [Running by itself](docs/run.md) | How do I start it and leave it alone? |
| [Training](docs/training.md) | How do I let it play nonstop and improve? |
| [Playing Foul Play](docs/foul-play.md) | How do I set up the strongest opponent? |
| [Team building](docs/meta-teams.md) | How does it build its own teams? |
| [Master teams](docs/masters.md) | Which teams does it play, and how were they chosen? |
| [Predicting opponents](docs/predicting-opponents.md) | How does it guess the next move, and does that help? |
| [Surprises](docs/surprises.md) | What does it do when a move doesn't work? |
| [Disguise](docs/disguise.md) | How does it recognize Zoroark? |
| [Bad luck and circles](docs/luck.md) | Does it plan for bad luck, and how does it avoid endless games? |
| [Team styles](docs/team-styles.md) | What does it know about rain, terrains, Regenerator and so on? |
| [Terastallization](docs/tera.md) | How does it expect and use Tera? |
| [Playing stall](docs/stall.md) | How does it win slowly? |
| [Frameworks](docs/frameworks.md) | How does it read the plan of the opponent's whole team? |
| [Battle rules](docs/showdown-rules.md) | Does the bot know Showdown's rules, and how is that checked? |
| [Opponent memory](docs/memory.md) | What does it remember about players, and does that help? |
| [The advisor](docs/advisor.md) | How do I get move suggestions, and when may I use them? |
| [Champions OU](docs/champions-ou.md) | How does Champions differ from Gen 9 OU? |
| [Repository layout](docs/layout.md) | Where does a file go? |
| [Changelog](CHANGELOG.md) | What changed in each version? |

## Playing fair

Showdown allows bots on the public ladder only if they are registered. This program only connects to a local server unless you run `ladder`, `challenge` or `accept` with `--public yes`. It doesn't check the registration, so register your bot first and read [Smogon's bot policy](https://www.smogon.com/forums/threads/initial-policy-on-bots.3789528/).

The [advisor](docs/advisor.md) is for unrated games against a friend who knows about it and agrees. It is never for the ladder, tournaments or strangers. It only reads text that you paste, and has no connection to Showdown.

## Credits

Built with help from Claude, Anthropic's AI assistant. The bots and papers this project learns from are credited in the [research notes](docs/research/existing-bots.md).

- Species, moves, items and Gen 9 sets are exported from [Pokémon Showdown](https://github.com/smogon/pokemon-showdown) (MIT).
- Damage is tested against [Smogon's damage calculator](https://github.com/smogon/damage-calc) (MIT).
- The model of what people do was learned from public Showdown replays. The replays themselves are not in this repository.
- The tournament teams come from public Showdown replays and Smogon's forums.
- The usage statistics, the Champions sets and Smogon's sample teams come from [pkmn/smogon](https://github.com/pkmn/smogon) (MIT). So does the sample Champions team, "AoA Mega Latios Offense" by clt125 and ultraman1.

The licences of the projects whose data is included are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

This is an unofficial fan project. It is not affiliated with Nintendo, Game Freak, The Pokémon Company, Smogon or Pokémon Showdown.
