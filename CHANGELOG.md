# Changelog

Notable changes to ou-bot, newest first. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [2026-12-26.2]

Not proven stronger than 2026-12-26.1 ([experiment](docs/experiments/2026-12-26-unseen-teams.md)).

### Added

- The bot learns about leads from its own games: it avoids a lead that did worse against a team than it expected, and expects the lead that an opponent uses against the team it brings (`--lead-results`, `--lead-teams`, [memory.md](docs/memory.md#learning-from-its-own-leads)).
- With `--reply` or `--reply-trial`, the bot studies players it has met ten times or more (`--regulars`, [predicting-opponents.md](docs/predicting-opponents.md#does-it-read-each-kind-of-opponent-well)).
- `./scripts/build_fast.sh` builds a bot that thinks about a third faster, and `oubot speed` measures it ([local-server.md](docs/local-server.md#a-faster-build)).
- `scripts/find_strongest.sh` looks for the strongest team against what the bot meets on the ladder. `oubot run` does that every week ([meta-teams.md](docs/meta-teams.md#the-strongest-team-for-the-ladder)).
- The team builder practices against the teams that the bot met on the ladder, refreshed every week.

### Changed

- A hyper offense team with Moltres is the sixth master team. It took the place of the Regenerator team, which lost to stall ([experiment](docs/experiments/2026-12-24-master-teams.md#hyper-offense-takes-the-regenerator-place-26-december)).
- The bot weighs each master team's exam and its ladder record together, and plays the better ones a little more often ([masters.md](docs/masters.md#which-master-plays)).
- The bot judges walls better: a Choice item cripples a wall, boosts count nothing against Unaware, and the game plan follows items that change hands ([stall.md](docs/stall.md)).
- The team builder no longer puts a status move on a Pokémon with a Choice item, except Trick, Switcheroo and Healing Wish.

### Fixed

- Former master teams stay out of play, even when their files are still there after an update.
- `oubot undo` and the ladder check take back the latest real change, even if the bot saved new scores after it.

## [2026-12-26.1]

As strong as 2026-12-25.2 in our matches, not stronger ([experiment](docs/experiments/2026-12-26-unseen-teams.md)). The gain is in what it can do.

### Added

- `oubot run` does everything by itself: it plays the ladder, accepts challenges, studies between the games, tests what it learned in an exam, and keeps only what holds up. `oubot report` shows how it goes, and `oubot undo` takes the latest change back ([run.md](docs/run.md)).
- The bot notices when one of its teams keeps losing on the ladder, and looks for a better set. `oubot grow --fix TEAM --slot POKEMON` does the same by hand ([meta-teams.md](docs/meta-teams.md#when-one-pokémon-keeps-losing)).
- The bot sees through Zoroark's disguise ([disguise.md](docs/disguise.md)).
- It learns abilities from what doesn't happen: poison that doesn't hurt means Magic Guard or Poison Heal ([surprises.md](docs/surprises.md#abilities-that-stay-silent)).
- It knows every Pokémon, move, item and ability of the main games, also abilities that work in stages, such as Gulp Missile ([showdown-rules.md](docs/showdown-rules.md#abilities-that-work-in-stages)). Two new tests compare them with the real Showdown.
- Strong team styles: the bot recognizes 24 plans instead of 7, and judges what weather, terrain, Regenerator and lasting hazards are worth (`--styles`, `--plan-fields`, [team-styles.md](docs/team-styles.md)).
- The team builder knows 22 themes (`oubot grow --theme NAME`, [meta-teams.md](docs/meta-teams.md#themes)), and a Regenerator team is the sixth master team.
- When the bot is ahead and the battle goes in circles, it tries something else instead of accepting a tie (`--circles`, [luck.md](docs/luck.md)).
- `--safe yes` picks the safer of two equally good moves. Off by default, because it didn't win more ([experiment](docs/experiments/2026-12-25-luck.md)).
- `ladder --watch N` saves public games of strong players while the bot plays ([human-replays.md](docs/human-replays.md)).
- `click-delay 20` or `long-pause 0`, typed while the bot plays, changes how long it waits before clicks ([ladder.md](docs/ladder.md#changing-it-while-the-bot-plays)).
- `nettool rounds` lets the neural networks learn from the bot's own long searches again and again. The new networks are still off ([experiment](docs/experiments/2026-12-25-network-rounds.md)).
- `scripts/unseen_teams.js` picks strong teams that the bot has never seen, for testing new versions.

### Changed

- The weekly update also refreshes what the bot knows about the game, and says what changed. What exists and what is allowed are now separate lists ([meta-teams.md](docs/meta-teams.md#what-exists-and-what-is-allowed)).
- The network that predicts opponents is three times as wide and learned from 2.5 million battles ([predicting-opponents.md](docs/predicting-opponents.md#do-more-battles-help)). `oubot learn` goes on from an existing network instead of starting over.
- When it judges a position, the bot knows that Quick Feet, Marvel Scale, Toxic Boost and Flare Boost profit from a status, as it already did for Guts.

### Removed

- The two networks that predict opponents are no longer in this repository, because the battles they learned from come without a stated license. `oubot learn` makes your own ([how](docs/predicting-opponents.md#do-more-battles-help)).

### Fixed

- A move that should have been a knockout but did nothing now counts as unexpected.
- Psychic Noise stops a Sitrus Berry in time, Stored Power has at least 60 power after Terastallizing to its type, Flying Press counts as Flying too, and Mold Breaker no longer ignores Tablets of Ruin.
- `scripts/weekly.sh` updated Showdown's rules only the first time, so a later ban could have gone unnoticed.

## [2026-12-25.2]

### Added

- Stall: 14 stall teams (`teams/stall`), extra knowledge that helps with every stall team, and two stall teams among the master teams ([stall.md](docs/stall.md)). `--style-practice no` turns the knowledge off.
- When a move does something unexpected, the bot looks for the reason among every item and ability. If it finds none, it stops counting on that move. It also stops repeating a choice that changes nothing (`--surprises`, [surprises.md](docs/surprises.md)).
- Every item that does something in Gen 9 OU, 41 more than before.
- The bot expects the opponent's Terastallization better, and the log shows a forecast each turn ([tera.md](docs/tera.md)).
- Fresh data: the last days count more than last month's statistics, and the bot starts an update by itself when its data is a week old (`--refresh`, [meta-teams.md](docs/meta-teams.md#staying-up-to-date)).
- Bans: the bot goes on with another team when Showdown refuses one, drops teams that are no longer allowed, and fills the empty places ([meta-teams.md](docs/meta-teams.md#bans)).
- In public games, the bot now and then pauses for 10 to 30 seconds before it clicks, when the clock has plenty left (`--long-pause`, [ladder.md](docs/ladder.md#long-pauses)).
- The long-term plan can calculate what a badly hurt Pokémon is still worth. Off by default (`--sacrifices`, [experiment](docs/experiments/2026-12-25-sacrifices.md)).
- Two more tests against the real Showdown, `ground_turns` and `ground_views`, for everything about touching the ground.
- New teams only join the pool after a match on a local server (`scripts/try_new_teams.sh`).

### Changed

- The bot no longer expects opponents to repeat what they did in earlier games, because that made it weaker (`--habits`, [experiment](docs/experiments/2026-12-25-old-choices.md)).
- `ladder` in public now accepts challenges too, and keeps a place free for them (`--challengers`, `--challenges no`).
- In public games, the bot waits a moment before clicking on 50% of its choices instead of 35%.
- `--public yes` works without `--registered yes`. Showdown still requires bots to be registered.
- The long-term plan knows Unaware, and which Pokémon can hold out by healing.

### Fixed

- After a Trick, the bot remembered our own item as theirs.
- Gravity, Magic Room, Gastro Acid, Smack Down, Block and moves that change an ability or a type now work as in Showdown ([experiment](docs/experiments/2026-12-25-roost-levitate-balloon.md)).
- A Pokémon that is only Flying becomes Normal for the rest of the turn after Roost. The bot thought it had no type at all.
- After a Sitrus Berry, a terrain seed or a Mirror Herb was used up, the bot could think that the Pokémon still held it.
- The opponent's moves with no uses left counted as having one left.
- When a screen lasts longer than five turns, the bot knows that its user holds Light Clay.

## [2026-12-25.1]

### Added

- Master teams: up to six different teams that the bot has practiced a lot, now its default in Gen 9 OU (three so far). `oubot masters` tests them, replaces weak ones and practices again when the meta changes ([masters.md](docs/masters.md)).
- Champions OU has learned numbers, a model of what people do, a long-term plan that knows Mega Evolution, and teams of its own ([experiment](docs/experiments/2026-12-24-champions-training.md)).
- Every team must fit together: rain needs partners that use it, somebody sets entry hazards, and so on ([meta-teams.md](docs/meta-teams.md#do-the-six-fit-together)).
- More variety: the teams shown last have to wait, and `oubot grow` looks for other versions of each team. `--playstyle rain` searches for one kind of team.
- The bot can predict what the opponent will do now, with two small neural networks that learned from replays. Off by default (`--reply`, [predicting-opponents.md](docs/predicting-opponents.md)). `--reply-trial 50` uses it in a random half of the ladder games.
- Frameworks: the bot reads what the opponent's whole team is built around, at team preview and again every turn, and guesses each hidden set to match (`--frameworks`, [frameworks.md](docs/frameworks.md)). `metatool frameworks` shows what it learned from battles between people.
- The bot counts moves that run out of PP when it judges a position ([experiment](docs/experiments/2026-12-24-power-points.md)).
- The bot prints its version when it starts, `oubot version` prints only that, and saved games say which version played them (`version` in `games.jsonl`).
- After an accidental stop, `ladder` goes back to its running games when it starts again.
- In public games, the bot sometimes waits a random moment between choosing and clicking (`--click-delay`, [ladder.md](docs/ladder.md#waiting-before-it-clicks)).
- A pool of the bot's own teams, which `oubot grow` keeps improving. It also invents original teams. The bot plays with the pool when you ask for it, or when a format has no master teams ([meta-teams.md](docs/meta-teams.md)).
- Playstyles: the builder drafts teams for sun, rain, sand, snow, hyper offense, bulky offense, balance and stall, and practices against each as often as people bring it. `metatool styles` shows which are common and which win.
- Anyone on Showdown can challenge the bot to unrated games: `oubot accept --public yes`, or `oubot ladder --challenges yes` next to rated ones ([ladder.md](docs/ladder.md)).
- The long-term plan knows about priority moves, and endgames are judged with their own numbers (`--late`, [experiment](docs/experiments/2026-12-24-priority-and-endgames.md)).
- Two tests against the real Showdown: `turns` plays the same turns in both games, and `views` checks that the bot understands the battle messages ([showdown-rules.md](docs/showdown-rules.md)).
- Rules that were missing: Bad Dreams, Poison Puppeteer, Magician, Pickpocket, Download, Trace, Battle Bond, Eject Button, Eject Pack, Quick Claw, Custap Berry, Mirror Herb, Skill Swap, Fickle Beam and others.
- A page with [every idea and how it did](docs/ideas.md).
- Project documentation: README, roadmap, devlog, decision records, experiment template and research notes.
- `include/rules.h`: stats, PP, shown HP percentages and status odds for Gen 9 OU and Champions OU, with a test against Showdown's simulator.
- The first playable bot: Monte Carlo tree search, a battle simulator, a damage calculator, opponent set prediction and a Showdown client, all in C++.
- Gen 9 OU and Champions OU, chosen with `--format`.
- Simple opponents to test against, batches with several battles at a time, and saved battle records.
- Replay pages made from saved battles.
- Tests for damage, rules, the simulator and Champions.
- A team builder that reads Smogon's usage statistics and makes strong or wacky teams. The bot uses it by default, and `metatool` runs it separately.
- The bot relies on strong teams. A wacky one joins only when it clearly beats them all in 400 new practice battles (`--style best`).
- Tournament teams as a second source for the team builder. This has shown no measurable gain so far.
- Rated games with `oubot ladder`. The public server stays off unless you turn it on and confirm that the bot is registered.
- Every game can be saved as data for programs, in `games.jsonl`.
- `accept` explains why it refuses a challenge.
- Set guesses based on ladder statistics.
- The bot saves its Terastallization longer.
- Memory of opponents between games, and a team choice that takes it into account.
- `advisor`, a separate program that suggests moves from pasted battle text.
- `oubot train` plays nonstop and learns how to judge positions. Every third round, a hunter looks for the bot's weaknesses.
- A long-term plan: who can win this battle late, and what stands in the way ([game-plan.md](docs/game-plan.md)).
- A model of what people do, learned from replays, that tells the search what to look at first (`--guide`).
- Scouting: the search values moves that reveal the opponent's sets (`--scout`).
- Off by default: mastered teams and lessons from losses, a profile of the opponent, hiding surprises, extra time on close turns, and a small neural network ([why](docs/experiments/2026-12-24-features-left-off.md)).
- Damage clues: the bot compares every hit with what each guessed set would do or take, and keeps the guesses that fit ([damage-clues.md](docs/damage-clues.md)).
- A second small network that suggests which moves to look at first (`--moves`), off by default.
- Sample teams, and guides for the local server and for playing Foul Play.
- `oubot challenge --public yes --user NAME` plays unrated games against one account on the public server ([ladder.md](docs/ladder.md)).
- Saved ladder games say whether the opponent was a registered bot (`opponent_bot`).

### Changed

- Games against people and other bots now use 3 seconds per choice and half of the processor, instead of half a second and 2 threads. On the ladder it is 8 seconds when it plays one game at a time. Thinking twice as long wins about 60% of games between equal bots.
- The search is faster.

### Fixed

- The bot could crash when the opponent's last Pokémon had come back with Revival Blessing, because it still counted as knocked out.
- The bot forgot Flash Fire when the ability was shown by its boost, and used a Fire move again. That cost a ladder game.
- The bot thought that its own Aurora Veil was bad for it ([experiment](docs/experiments/2026-12-24-aurora-veil.md)).
- When an opponent hid a battle, the bot left it, lost on time and saved nothing. It now plays on under the battle's new name.
- Many rules now match Showdown: Taunt, Encore and Disable on a move that was already chosen, the order of effects at the end of a turn, Phantom Force and similar moves, Defiant, trapping moves, and more. In 24,050 new turns, 99.6% end exactly the same, up from 94.3%.
- The bot reads battles more exactly: Regenerator on the bench, Pressure, Magic Bounce, Substitute, Heavy-Duty Boots after a double switch, and effects that last 8 turns.
- Guesses at a set no longer contradict the speed that was seen, and Pokémon without known sets get likely moves.
- `ladder` could stop playing without a word: when the server dropped its search, or when the connection went dead without closing. It now notices both, and says every five minutes that it is still running.
- Plates, such as Earth Plate, now raise damage in the bot's calculations. It used to ignore them.
- After Roost, the bot knows for the rest of that turn that a Flying type can be hit by Ground moves.
- On a busy computer, a guess at the opponent's team could get no thinking time at all. If that happened to every guess, the bot picked its first legal choice.
- With five ladder games at once, a very long game could lose on time while the others were still thinking. Now all games hurry when one is short of time.
