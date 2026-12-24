# Existing bots

Checked on December 24, 2026. Results are reported by each bot's author unless noted. GXE is the estimated chance of beating an average ladder player.

## How they work

- **Search:** the bot simulates possible turns from the current position and picks the move that turns out best. No training is needed, but each move takes time to compute.
- **Self-play:** a neural network plays a huge number of games against itself and learns which choices win. Training is expensive, but choosing a move is quick. A short search can be added on top.
- **Language model:** a general language model is given the battle as text and asked for a move, sometimes with search. These trail far behind in OU.

## Bots that have played Gen 9 OU

| Bot | Approach | Best reported result | Code |
| --- | --- | --- | --- |
| [Pokérus](https://www.smogon.com/forums/threads/pokerus-selfplay-teambuilder-bot-reached-1-on-gen9-ou-ladder.3790884/) | Self-play, no search, plus a model that builds teams | Claims #1; profile showed 2059 Elo and 91.2% GXE on December 2, 2026 | No plans to release |
| [Team LittleStar](https://globalresearchspace.com/space?star=W7238283620) | Smaller copy of a large model, then self-improvement and search | #21, and #22 at 1867 Elo in a later run | None found |
| [Foul Play](https://pmariglia.github.io/posts/foul-play) | Monte Carlo tree search, no neural network | Top 100, 1879 peak Elo, 80% GXE | [Open, GPL-3.0](https://github.com/pmariglia/foul-play) |
| [Metamon Kakuna](https://github.com/UT-Austin-RPL/metamon) | Learns from human replays, then self-play | 71% GXE; no rank found | Open, MIT |
| [PokéChamp](https://arxiv.org/html/2503.04094v1) | Language model plus search | Above 1300 Elo after 50 games in September 2024 | Open; license not checked |

Foul Play's GPL-3.0 license would also apply to this bot if we distributed it with Foul Play's code inside. Running Foul Play as a separate opponent is the simpler use.

## How realistic the targets are

These are judgements, not measurements.

- **Top 100:** realistic.
- **Top 25:** achievable, but hard.
- **#1:** possible, but a long shot for one person. Pokérus reports about 5 billion self-play games.

## The ladder on December 24, 2026

| Rank | Elo | GXE |
| --- | --- | --- |
| 1 | 1943 | 89.2% |
| 10 | 1803 | 82.5% |
| 20 | 1759 | 84.0% |
| 100 | 1688 | 80.1% |

Source: [Gen 9 OU ladder](https://pokemonshowdown.com/ladder/gen9ou). This is a single snapshot, and the top moves around.

## Rules for bots

[Smogon's policy](https://www.smogon.com/forums/threads/initial-policy-on-bots.3789528/) calls running an unregistered bot "a bannable offense". Players choose whether to face bots, and games against bots do not change a human's rating. Staff say the plan "is not set in stone", so read it again before laddering.

## Not verified

- Pokérus's #1 rests on its author's post. The profile rating fits the claim but does not prove it.
- Team LittleStar's results come from a summary page, because the original paper could not be opened.
