# Roadmap

The plan for ou-bot, the bot in this repository.

Each milestone has a test that says when it is done. Tick a box only when the evidence is in the [devlog](devlog/README.md) or in [experiments](experiments/README.md).

## 1. A bot that finishes battles (done)

- [x] A Showdown server runs locally
- [x] The C++ bot connects, picks a legal OU team and chooses moves and switches
- [x] It finishes a batch of local battles with no crashes and no illegal choices

## 2. A bot we can measure

- [x] Win rates against simple baseline bots are recorded
- [x] Foul Play runs locally as a stronger opponent
- [x] Metamon's Kakuna model runs locally too
- [ ] Any two versions of the bot can be compared with one command

## 3. A bot that is strong

The approach: [keep the search, and learn how it judges positions](decisions/0006-learn-to-judge-positions.md).

- [x] It is ahead of Foul Play in local battles ([71 to 29](experiments/2026-12-24-complete-version.md))
- [x] It is ahead of Kakuna in local battles ([69 to 31, later 72 to 28](experiments/2026-12-24-kakuna.md))
- [x] It [learns from its own games](training.md)
- [x] It learns from [battles between people](human-replays.md)
- [ ] The [small neural network](network.md) beats the learned formula, and is switched on
- [x] It [remembers opponents](memory.md) between games
- [x] It [improves its own teams](meta-teams.md#teams-that-get-better-the-pool) and invents original ones
- [x] It [plays stall](stall.md)
- [x] It [notices when something is wrong](surprises.md) and looks for the reason
- [ ] It knows when to [give a Pokémon up](experiments/2026-12-25-sacrifices.md)
- [ ] It [finds a team](experiments/2026-12-26-strongest-teams.md) that is proven stronger than its master teams
- [ ] It wins as often against [stall](experiments/2026-12-26-unseen-teams.md) as against other teams
- [x] It [sees through Zoroark's disguise](disguise.md)
- [x] It can [run by itself](run.md): play, study, test and report
- [ ] Running by itself makes it stronger, measured on the ladder
- [x] It plays a few well-practiced [master teams](masters.md)
- [ ] [Predicting the opponent's next move](predicting-opponents.md) wins more ladder games, and is switched on
- [x] Its battle rules are [checked against the real Showdown](showdown-rules.md)
- [x] A [team builder](meta-teams.md) follows the current meta and recent usage, and makes both strong meta teams and original, wacky ones. The bot relies on the strong ones, unless a wacky team proves exceptional

## 4. The public ladder

- [ ] Smogon's bot policy is read again, since staff say it may change
- [x] The bot can [play rated games](ladder.md), first on a local copy of the public setup, then in public
- [x] The bot account is registered
- [x] The [first public games](experiments/2026-12-24-first-ladder-games.md) are played: 24 won, 7 lost. The [next 55](experiments/2026-12-25-more-ladder-games.md): 42 won, 13 lost. [All versions](experiments/2026-12-25-ladder-by-version.md)
- [ ] Top 100, then top 25, then #1

On December 24, 2026, rank 100 was at 1688 Elo and #1 was at 1943 Elo. See the [research notes](research/existing-bots.md) for how realistic each target looks.

## Alongside: Pokémon Champions

The [target format](decisions/0004-champions-format.md) is Champions OU on Showdown, which is 6v6 singles.

- [x] Stats, PP, shown HP and status odds are written and match Showdown's simulator
- [x] The shared simulator supports Mega Evolution
- [x] It [learned from its own games and from people](experiments/2026-12-24-champions-training.md) in Champions too
- [ ] Moves, abilities and items that changed in Champions are handled
- [x] It finishes a batch of local Champions battles, with [win rates recorded](experiments/2026-12-24-champions-baselines.md)
