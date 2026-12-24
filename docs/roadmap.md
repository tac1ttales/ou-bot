# Roadmap

The plan for ou-bot, the bot in this repository.

Each milestone has a test that says when it is done. Tick a box only when the evidence is in the [devlog](devlog/README.md) or in [experiments](experiments/README.md).

## 1. A bot that finishes battles (in progress)

- [ ] A Showdown server runs locally
- [ ] The C++ bot connects, picks a legal OU team and chooses moves and switches
- [ ] It finishes a batch of local battles with no crashes and no illegal choices

## 2. A bot we can measure

- [ ] Win rates against simple baseline bots are recorded
- [ ] Foul Play and Metamon's Kakuna model run locally as stronger opponents
- [ ] Any two versions of the bot can be compared with one command

## 3. A bot that is strong

The approach here is [still open](decisions/0003-bot-approach.md).

- [ ] It clearly beats Foul Play and Kakuna in local battles
- [ ] A team builder follows the current meta and recent usage, and makes both strong meta teams and original, wacky ones

## 4. The public ladder

- [ ] Smogon's bot policy is read again, since staff say it may change
- [ ] The bot account is registered
- [ ] Top 100, then top 25, then #1

On December 24, 2026, rank 100 was at 1688 Elo and #1 was at 1943 Elo. See the [research notes](research/existing-bots.md) for how realistic each target looks.

## Alongside: Pokémon Champions

The [target format](decisions/0004-champions-format.md) is Champions OU on Showdown, which is 6v6 singles.

- [x] Stats, PP, shown HP and status odds are written and match Showdown's simulator
- [ ] The shared simulator supports Mega Evolution (works in development, not merged yet)
- [ ] Moves, abilities and items that changed in Champions are handled
- [x] It finishes a batch of local Champions battles, with [win rates recorded](experiments/2026-12-24-champions-baselines.md)
