# Experiments

Every strength claim in this project points to an entry here.

| Date | Question | Result |
| --- | --- | --- |
| 2026-12-26 | [What can the bot learn from a regular opponent?](2026-12-26-regulars.md) | Which leads fail against a team. The gain is calculated, up to 1 point. Two other ideas showed no gain and weren't built |
| 2026-12-26 | [Can the bot build stronger teams when it knows what the ladder plays?](2026-12-26-strongest-teams.md) | Not proven yet: the first find won 77%, then 59% in new games. Against stall its teams differ hugely, from 10% to 83% |
| 2026-12-26 | [Which decisions go wrong against walls?](2026-12-26-walls.md) | It hardly considered Trick, and counted boosts that Unaware ignores. Fixed, but no gain in battles |
| 2026-12-26 | [How much does a faster program help?](2026-12-26-faster-build.md) | A third more thinking wins about 52%: 990 won, 910 lost |
| 2026-12-26 | [What decides long games?](2026-12-26-long-games.md) | Clear patterns in 38,035 long battles between people, but correcting the bot's formula with them doesn't win more: 962 won, 1,035 lost, 3 tied. Not used |
| 2026-12-26 | [Can the bot beat strong teams it has never seen? Are the new versions stronger?](2026-12-26-unseen-teams.md) | It wins about 70% against them, with the new and the old version alike. Stall is the hardest. Neither 2026-12-26.1 nor 2026-12-26.2 is proven stronger than the version before |
| 2026-12-26 | [Does the bot see through Zoroark's disguise?](2026-12-26-disguise.md) | Yes. When it is at least 90% sure, it is right 98% of the time. 170 won, 128 lost, 2 tied with a Zoroark on both teams |
| 2026-12-26 | [Does the bot know abilities that work in stages?](2026-12-26-stage-abilities.md) | Now yes: 86% of 42,887 special turns were right, now 99.9%. Matches are even: 155 won, 155 lost, 2 tied |
| 2026-12-25 | [Do the neural networks keep improving when they learn from themselves?](2026-12-25-network-rounds.md) | Hardly: 1,025 to 968 for round 4 against round 1. No difference against Foul Play: 80 and 79 of 100. Off |
| 2026-12-25 | [Can the bot play around bad luck, and stop going in circles?](2026-12-25-luck.md) | Safer moves show no gain, 479 won, 521 lost. Off. Leaving circles stopped the ties while ahead. On |
| 2026-12-25 | [Does knowing what strong team styles are worth help?](2026-12-25-team-styles.md) | Winners are predicted better, but no gain is proven: 1,007 won, 959 lost |
| 2026-12-25 | [Does `oubot run` work without anybody watching?](2026-12-25-oubot-run.md) | Yes, in tests on a private server. Whether it gets stronger that way is open |
| 2026-12-25 | [Is version 2026-12-25.2 better than 2026-12-25.1?](2026-12-25-second-update.md) | With its own teams yes: 143 won, 108 lost, thanks to two stall teams. With the same teams about even: 123 to 114 |
| 2026-12-25 | [How has each version done on the ladder?](2026-12-25-ladder-by-version.md) | 82 won, 28 lost, then 138 won, 37 lost. Highest rating 1894 |
| 2026-12-25 | [Should the bot expect opponents to repeat old choices?](2026-12-25-old-choices.md) | No: 186 of 300 without that, 144 of 300 with it. Turned off |
| 2026-12-25 | [Can the bot learn to play stall?](2026-12-25-stall.md) | Yes: 201 won, 78 lost, 1 tied on a server with 14 stall teams. Before: 107 won, 50 lost, 3 tied |
| 2026-12-25 | [Does the bot understand why a move didn't work?](2026-12-25-surprises.md) | Yes, and it guesses hidden items better. No gain shown in battles: 153 won, 146 lost, 1 tied |
| 2026-12-25 | [Does the bot expect the opponent's Terastallization?](2026-12-25-tera.md) | Clearly better than before, but matches are even: 603 won, 596 lost, 1 tied |
| 2026-12-25 | [Does the bot know who touches the ground?](2026-12-25-roost-levitate-balloon.md) | Now yes: 88% of 21,442 special turns were right, now 99.99%. No proven gain: 170 won, 148 lost, 2 tied |
| 2026-12-25 | [Does the bot give Pokémon up, and set up, at the right moment?](2026-12-25-sacrifices.md) | Setting up mostly, sacrifices less often. A new calculation shows no gain: 407 won, 389 lost, 4 tied. Off |
| 2026-12-25 | [What if Zamazenta were banned?](2026-12-25-pretend-ban.md) | The bot replaced its teams in about ten minutes. The new ones won 211 of 400 against sample teams |
| 2026-12-25 | [Is the completed version better than the one on the ladder?](2026-12-25-completed-version.md) | With its own teams yes: 126 won, 74 lost. With the same teams about even: 168 to 152, 1 tied |
| 2026-12-25 | [Are teams that fit together as strong?](2026-12-25-teamwork.md) | Yes, but not stronger: 495 of 1,000 against the old teams |
| 2026-12-25 | [How did the next 55 ladder games go?](2026-12-25-more-ladder-games.md) | 42 won, 13 lost. Two losses came from misreading the battle, both fixed |
| 2026-12-24 | [Are a few tested master teams better than what the bot builds?](2026-12-24-master-teams.md) | Yes: 338 of 600 against the bot's own pool. One of the four was dropped later |
| 2026-12-24 | [Does the bot play better when it predicts people?](2026-12-24-predicting-opponents.md) | It predicts them better, but matches against bots show no gain. Off until a ladder trial |
| 2026-12-24 | [Does training also help in Champions OU?](2026-12-24-champions-training.md) | Yes: 331 won, 207 lost, 2 tied. Its own teams are no better than fresh ones |
| 2026-12-24 | [Does reading the plan of the whole team help?](2026-12-24-frameworks.md) | Much better guesses, but matches are even: 993 won, 1,005 lost, 3 tied |
| 2026-12-24 | [Should the bot care about running out of PP?](2026-12-24-power-points.md) | No gain shown: 711 won, 685 lost, 4 tied. On, because it costs nothing |
| 2026-12-24 | [Is the complete version better than the one before?](2026-12-24-complete-version.md) | Yes: 228 to 166 with the same teams, 277 to 114 with its own. Against Foul Play 71 to 29 |
| 2026-12-24 | [Why did the bot think its own Aurora Veil was bad?](2026-12-24-aurora-veil.md) | It had seen it in only 42 positions. Learned again with battles made for it: 595 won, 504 lost with screens on both teams |
| 2026-12-24 | [Does the bot get stronger when it knows Showdown's rules better?](2026-12-24-showdown-rules.md) | Probably: 212 won, 170 lost, 3 tied against the version before |
| 2026-12-24 | [Can the bot invent strong teams of its own?](2026-12-24-original-teams.md) | Yes: two original teams won 550 of 1,000 against freshly built strong teams |
| 2026-12-24 | [Do teams that the bot keeps improving beat freshly built ones?](2026-12-24-team-pool.md) | Yes, on average: 557 of 1,000. Three of its six teams made the difference |
| 2026-12-24 | [Do priority moves in the plan and separate endgame numbers help?](2026-12-24-priority-and-endgames.md) | Winners are predicted clearly better, but matches against ourselves are even: 355 won, 345 lost |
| 2026-12-24 | [Does the opponent's playstyle tell us their hidden sets?](2026-12-24-style-guesses.md) | Too little on its own: at most about one point of win rate. A [wider version](2026-12-24-frameworks.md) was built later |
| 2026-12-24 | [Do our guesses break down where alpha-poke's did?](2026-12-24-alpha-poke-lessons.md) | They did, in rare cases. Fixed: with unusual speed, wrong guesses fell from 24% to 0% |
| 2026-12-24 | [How did the first public ladder games go?](2026-12-24-first-ladder-games.md) | 24 won, 7 lost, rating 1000 to 1379. Games played to the end: 7 to 7 |
| 2026-12-24 | [Does learning their sets from damage help?](2026-12-24-damage-clues.md) | Much better guesses, and a small gain: 766 won, 672 lost, 2 tied |
| 2026-12-24 | [Do teams get better when the builder knows about playstyles?](2026-12-24-playstyles.md) | Probably a little: 538 of 1,000 against the teams from before |
| 2026-12-24 | [Should the bot rely on strong teams?](2026-12-24-strong-teams.md) | Yes: 293 of 500 against the old mix with wacky teams. No wacky team was good enough in five builds |
| 2026-12-24 | [How does the bot do against Metamon's Kakuna?](2026-12-24-kakuna.md) | Ahead: 69 won, 31 lost. A later version won 72 and lost 28 |
| 2026-12-24 | [Can the bot learn by itself which moves to think about first?](2026-12-24-move-network.md) | About as well as from people: 1,521 won, 1,471 lost |
| 2026-12-24 | [Does searching with hidden sets make the bot stronger?](2026-12-24-scouting.md) | Scouting yes: 755 won, 612 lost, 4 tied. Hiding no |
| 2026-12-24 | [Is the bot ahead of Foul Play now?](2026-12-24-foul-play-final.md) | Yes: 67 won, 33 lost |
| 2026-12-24 | [Does the neural network do better against Foul Play?](2026-12-24-foul-play-network.md) | No difference: 67 won, 33 lost, the same as without it |
| 2026-12-24 | [Do practicing a team and studying losses make the bot stronger?](2026-12-24-mastery-and-lessons.md) | It depends on the team. Clearly for stall, 71% instead of 60%. Not for three others |
| 2026-12-24 | [Which new features did not prove themselves?](2026-12-24-features-left-off.md) | Extra time, mastered teams, hiding surprises and, so far, the neural network. They are off |
| 2026-12-24 | [Can it play five long games without losing on time?](2026-12-24-battle-clock.md) | One was lost at turn 222. After the fix, one finished after 363 turns, and four were past turn 295 without a loss on time |
| 2026-12-24 | [Which new parts help when the sets are hidden?](2026-12-24-hidden-sets.md) | Scouting, human replays and the long-term plan. Together 133 won, 77 lost against the version before |
| 2026-12-24 | [Do replays of battles between people make the bot stronger?](2026-12-24-human-replays.md) | A little, as a guide for the search: about 54% of 1,900 |
| 2026-12-24 | [Does thinking about the whole battle make the bot stronger?](2026-12-24-game-plan.md) | Yes: 505 won, 394 lost, 1 tied |
| 2026-12-24 | [Can the bot learn to judge positions from its own games?](2026-12-24-self-play-learning.md) | Yes. It went from probably behind Foul Play to about even: 76 won, 74 lost |
| 2026-12-24 | [Does the advisor read a battle correctly?](2026-12-24-advisor.md) | Mostly: HP within 2 points in 97% of checks. Whether its advice helps was not measured |
| 2026-12-24 | [Does remembering opponents win more games?](2026-12-24-opponent-memory.md) | Not clearly. Choosing a team for the opponent looked useful at first, but a second test did not confirm it |
| 2026-12-24 | [Do better guesses and a later Terastallization help?](2026-12-24-guessing-and-tera.md) | Terastallizing later probably helps a little. Still 20 to 30 against Foul Play |
| 2026-12-24 | [Does tournament data make better teams?](2026-12-24-tournament-data.md) | No measurable gain: 254 of 400 with it, 266 of 400 without |
| 2026-12-24 | [Do the teams the bot builds for itself help?](2026-12-24-built-teams.md) | Somewhat: 117 of 200 against Smogon's sample teams, which it also practises against |
| 2026-12-24 | [How does the bot do against Foul Play with its own set collection?](2026-12-24-foul-play-rematch.md) | Probably behind: 20 won, 30 lost |
| 2026-12-24 | [How does the first Gen 9 OU bot do against other bots?](2026-12-24-gen9-ou-first-batches.md) | About even with a limited Foul Play: 23 won, 27 lost. Beats simple bots |
| 2026-12-24 | [Can it play Champions OU, and beat simple bots?](2026-12-24-champions-baselines.md) | Yes: 90 of 100 against a strongest-attack bot. Weak opponents only |

To add one, copy [the template](template.md).

## Ground rules

- Write down the question and the number of battles before starting.
- Report wins, losses, ties and crashes, not only the win rate.
- Record the exact commit, teams and opponent version, so the run can be repeated.
- Give the uncertainty. With 100 battles, a 50% win rate is only known to within about 10 points either way.
- Keep results that disappoint.
