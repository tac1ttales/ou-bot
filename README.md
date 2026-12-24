# ou-bot

A Pokémon bot, written in C++, that plays Pokémon Showdown's Gen 9 OU singles format. The long-term goal is the top of the OU ladder.

Every decision and result is recorded, including the ones that don't work out.

> **Status: early development.** There are no battle results yet. The bot has not played on the public ladder.

## Where things stand

| Part | Status |
| --- | --- |
| Research on existing bots | First pass done, see [existing bots](docs/research/existing-bots.md) |
| C++ bot that finishes local OU battles | In progress |
| Win rates against baseline bots | Not started |
| Public ladder | Not started, needs a registered bot account |
| Pokémon Champions bot | [Rules](docs/champions-ou.md) written and tested; it cannot play battles yet |

The full plan is in the [roadmap](docs/roadmap.md).

## Results

None yet. A result is added here only when it has an entry in [experiments](docs/experiments/README.md) that says how it was measured.

## Build and run

There is no playable bot yet. The one finished piece is the rules layer, which holds the numbers that differ between Gen 9 OU and Champions OU. You need a C++20 compiler, such as g++ 13, to test it:

```sh
g++ -std=c++20 -Wall -Wextra -Iinclude tests/test_rules.cpp -o test_rules
./test_rules tests/rules_fixture.txt
```

It compares our rules with 6,191 answers recorded from Showdown's own simulator, and should end with `0 failed`.

## Finding your way around

| Document | What it answers |
| --- | --- |
| [Roadmap](docs/roadmap.md) | What comes next, and how do we know a step is done? |
| [Devlog](docs/devlog/README.md) | What happened, and when? |
| [Decisions](docs/decisions/README.md) | Why was it built this way? |
| [Experiments](docs/experiments/README.md) | How strong is it, and how was that measured? |
| [Research](docs/research/existing-bots.md) | How do other bots do it? |
| [Champions OU rules](docs/champions-ou.md) | How does Champions differ from Gen 9 OU? |
| [Repository layout](docs/layout.md) | Where does a file go? |
| [Changelog](CHANGELOG.md) | What changed in each version? |

## Playing fair

Showdown allows bots on the public ladder only if they are registered. This bot will be tested on a local server, and will not join the public ladder until it is registered under [Smogon's bot policy](https://www.smogon.com/forums/threads/initial-policy-on-bots.3789528/).

## Credits

Built with help from Claude, Anthropic's AI assistant. The bots and papers this project learns from are credited in the [research notes](docs/research/existing-bots.md).

The sample Champions team is "AoA Mega Latios Offense" by clt125 and ultraman1, from the [pkmn/smogon](https://github.com/pkmn/smogon) data repository (MIT).

This is an unofficial fan project. It is not affiliated with Nintendo, Game Freak, The Pokémon Company, Smogon or Pokémon Showdown.
