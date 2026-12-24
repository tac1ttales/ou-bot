# Changelog

Notable changes to ou-bot, newest first. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- Project documentation: README, roadmap, devlog, decision records, experiment template and research notes.
- `include/rules.h`: stats, PP, shown HP percentages and status odds for Gen 9 OU and Champions OU, with a test against Showdown's simulator.
- The first playable bot: Monte Carlo tree search, a battle simulator, a damage calculator, opponent set prediction and a Showdown client, all in C++.
- Gen 9 OU and Champions OU, chosen with `--format`.
- Simple opponents to test against, batches with several battles at a time, and saved battle records.
- Replay pages made from saved battles.
- Tests for damage, rules, the simulator and Champions.
- A team builder that reads Smogon's usage statistics and makes strong or wacky teams. The bot uses it by default, and `metatool` runs it separately.
- Tournament teams as a second source for the team builder. This has shown no measurable gain so far.
- Sample teams, and guides for the local server and for playing Foul Play.
