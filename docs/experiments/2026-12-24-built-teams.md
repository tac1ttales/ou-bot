# 2026-12-24: Do the teams the bot builds for itself help?

## Setup

- **Both sides:** our search bot, 0.1 seconds per choice, so only the teams differ
- **Teams:** a mix of strong and wacky teams that the bot built when it started, against Smogon's sample teams
- **Format:** `gen9ou` on a local Showdown server
- **Hardware:** not recorded

## Result

| Our built teams were | Wins | Losses | Win rate (95% interval) |
| --- | --- | --- | --- |
| Challenging | 62 | 38 | 62% (52% to 71%) |
| Accepting | 55 | 45 | 55% (45% to 64%) |
| Together | 117 | 83 | 58.5% (52% to 65%) |

No choice was refused and no battle crashed.

[Team building](../meta-teams.md#results) has more results, from teams made with the longer build in `metatool`.

Champions OU was only checked briefly: with built teams, the bot won 6 of 6 against a bot that always picks the strongest hit.

## What it means

With this bot playing, the built teams do somewhat better than Smogon's sample teams.

## What it does not show

- **Results against new teams.** The builder practises against the same sample teams, which flatters it. Against teams it had never seen, teams from the longer build were only a little ahead of the sample teams, and the ranges overlapped.
- **Results against other bots or people.** Our bot played both sides, and a team that suits it may not suit anyone else.
