# Every idea and how it did

What we tried to make the bot stronger, and what came of it. An idea is only switched on when it wins matches. The [ground rules](experiments/README.md#ground-rules) say how we test.

## On: it helped

| Idea | In plain words | Result |
| --- | --- | --- |
| [Learning from its own games](experiments/2026-12-24-self-play-learning.md) | The bot plays itself and finds better numbers for judging a position | 167 of 300 against the numbers a person picked |
| [Long-term plan](experiments/2026-12-24-game-plan.md) | Who can win this battle late, and what stands in the way? | 505 won, 394 lost, 1 tied |
| [Scouting](experiments/2026-12-24-scouting.md) | Value moves that make the opponent show something | 755 won, 612 lost, 4 tied |
| [Guide from people](experiments/2026-12-24-human-replays.md) | First look at what people would do | about 54% of 1,900 |
| [Damage clues](damage-clues.md) | A hit that is too strong or too weak tells you about their set | much better guesses; 766 won, 672 lost, 2 tied |
| [Strong teams only](experiments/2026-12-24-strong-teams.md) | A wacky team plays only if it beats all the strong ones | 293 of 500 against the old mix |
| [A pool of its own teams](experiments/2026-12-24-team-pool.md) | Keep the best teams, change one thing at a time, and keep a change only if it clearly wins more | 557 of 1,000 against freshly built teams |
| [Master teams](masters.md) | Keep a few tested teams and practice each for 6,000 battles | 342 of 600 against the bot's own pool. The final three: [126 won, 74 lost](experiments/2026-12-25-completed-version.md) against the version on the ladder |
| [Playing stall](stall.md) | Know how slow teams win: healing, empty moves, and Pokémon that ignore boosts | 201 won, 78 lost, 1 tied with 14 stall teams. Before, with a little less time to think: 107 won, 50 lost, 3 tied |
| [Not expecting old choices again](experiments/2026-12-25-old-choices.md) | People don't repeat a move just because the same two Pokémon met before | 186 of 300 without the old choices, 144 of 300 with them, against an opponent it knew well |
| [Training for Champions OU](experiments/2026-12-24-champions-training.md) | Learn numbers, a plan and habits for Champions too | 331 won, 207 lost, 2 tied against the version before |
| [Original teams](experiments/2026-12-24-original-teams.md) | Invent teams around rare Pokémon, and improve them before judging them | 550 of 1,000 against freshly built teams |
| [Checking the rules against the real Showdown](showdown-rules.md) | Play the same turn in both games and see if it ends the same | 94.3% of turns were exactly the same, now 99.6%; 212 won, 170 lost, 3 tied |
| [Practice for rare moves](experiments/2026-12-24-aurora-veil.md) | Play battles made for Aurora Veil and screens, because the bot had hardly seen them | 595 won, 504 lost, 1 tied, but only where both teams have a screens Pokémon |
| More thinking time | 3 seconds per choice, or 8 on the ladder | twice the time wins about 60% |

All the changes of December 24 up to the evening were also [tested together](experiments/2026-12-24-complete-version.md): 228 won, 166 lost against the afternoon version with the same teams, and 277 to 114 with each version's own teams.

## On, but the gain is not proven

| Idea | In plain words | Result |
| --- | --- | --- |
| [Playstyles](experiments/2026-12-24-playstyles.md) | Build teams for every style, and practice against each as often as people bring it | 538 of 1,000, probably a small gain |
| [Priority moves in the plan, and endgame numbers](experiments/2026-12-24-priority-and-endgames.md) | Know that Sucker Punch can finish a faster foe, and judge endgames with their own numbers | predicts winners clearly better, but 355 to 345 in matches |
| [Reading the plan of the whole team](frameworks.md) | Six names at team preview already say a lot: a Sticky Web team carries other items than a stall team | hidden items guessed right 57% of the time instead of 48% (at turn 10), but [993 won, 1,005 lost, 3 tied](experiments/2026-12-24-frameworks.md) |
| [Counting moves that run out](experiments/2026-12-24-power-points.md) | A Pokémon whose healing move is used up is worth less | 711 won, 685 lost, 4 tied |
| [Looking for the reason when a move fails](surprises.md) | Notice that Nuzzle didn't paralyze, and suspect a Covert Cloak | hidden items guessed right 52% of the time instead of 46%; 153 won, 146 lost, 1 tied |
| [Expecting their Terastallization](tera.md) | Which type will it be, who gets it, and when? | clearly better guesses; 603 won, 596 lost, 1 tied |
| [Seeing through Zoroark's disguise](disguise.md) | Work out how likely it is that the Pokémon in front of us is really Zoroark | 170 won, 128 lost, 2 tied when both teams have one; 96 to 101 and 3 ties without one |
| [Leaving circles](luck.md) | When ahead in a battle that goes round in circles, try something else instead of accepting a tie | no ties while ahead in 60 stall battles, 10 in 120 before |
| [A faster build](experiments/2026-12-26-faster-build.md) | The compiler watches the bot think, then arranges the program for that | thinks a third faster; that much more time won 990 and lost 910 |
| [Learning which leads fail](experiments/2026-12-26-regulars.md) | After losing with a lead against a team, try another one | a gain of up to 1 point is calculated, not measured in games |
| [Judging walls better](experiments/2026-12-26-walls.md) | Trick a Choice item onto a wall, and don't trust boosts against Unaware | right on the lost turns, but 50.2% of 1,500 and 49.4% of 2,000 battles, so no gain |
| [Strong team styles](team-styles.md) | Know what weather, terrain, Regenerator and lasting hazards are worth, and recognize 24 plans instead of 7 | winners predicted better, but [1,007 won, 959 lost](experiments/2026-12-25-team-styles.md), so no proven gain |
| [Noticing abilities that stay silent](experiments/2026-12-26-unseen-teams.md) | Poison that doesn't hurt means Magic Guard or Poison Heal | 415 abilities known instead of 327 in 190 battles, none of the new ones wrong; wins not tested separately |
| [Abilities that work in stages, and the whole Pokédex](experiments/2026-12-26-stage-abilities.md) | Know every Pokémon, move, item and ability, whatever is legal at the moment | 86% of 42,887 special turns were right, now 99.9%; 155 won, 155 lost, 2 tied |
| [Roost, Levitate and Air Balloon](experiments/2026-12-25-roost-levitate-balloon.md) | Know exactly who touches the ground, also with Gravity and other rare effects | 88% of 21,442 special turns were right, now 99.99%; 170 won, 148 lost, 2 tied |
| [Teams that must fit together](experiments/2026-12-25-teamwork.md) | No rain team without Pokémon that use the rain | 495 of 1,000 against the old teams, so about as strong. Kept because the teams make sense |
| [Better guesses for unusual Pokémon](experiments/2026-12-24-alpha-poke-lessons.md) | Handle Pokémon that are faster than their usual sets, or have no known sets | wrong speed guesses nearly gone; wins not tested |
| [Remembering opponents](experiments/2026-12-24-opponent-memory.md) | Use what we saw in earlier games against them | 232 of 400 with it, 211 of 400 without |
| [Ladder statistics for guesses](experiments/2026-12-24-guessing-and-tera.md) | Guess sets from what people really use | better guesses, but 106 of 200 games |
| [Terastallizing later](experiments/2026-12-24-guessing-and-tera.md) | Save it for when it matters | 113 of 200 |

## Off: it didn't prove itself

| Idea | In plain words | Result |
| --- | --- | --- |
| [Neural network](network.md) | Judge positions with a small network instead of the formula | 1,496 to 1,311 against our own bot, but [no better against Foul Play](experiments/2026-12-24-foul-play-network.md) |
| [Second network](experiments/2026-12-24-move-network.md) | Learn by itself which moves to look at first | 1,521 to 1,471 against the guide from people |
| [Networks that teach themselves in rounds](experiments/2026-12-25-network-rounds.md) | The bot's long searches teach the networks, which then guide the next searches | round 4 against round 1: 1,025 to 968 and 7 ties. 57% at 20 ms, but no proven gain at 150 ms or against Foul Play |
| [Safer moves](experiments/2026-12-25-luck.md) | Of two equally good moves, take the one that a critical hit or a miss can't ruin | 479 won, 521 lost. The search already counts the risk |
| [A network for each regular opponent](predicting-opponents.md#does-it-read-each-kind-of-opponent-well) | Study the battles against a player we have met ten times or more | for a bot we met 174 times, right 55.3% of the time instead of 53.0%; against a stand-in 79.5% instead of 77.6%, which is within luck. Only works with the predictions, so it is off with them |
| [Practice for a team you choose yourself](experiments/2026-12-24-mastery-and-lessons.md) | Use the practice numbers outside the master teams | helped the stall team, 71% instead of 60%. No clear gain for three others |
| [Predicting the opponent's next move](predicting-opponents.md) | Two small neural networks learn from people what the opponent will do now | top guess right 46.8% instead of 40.7% in ladder games, but 448 to 451 against itself and no gain against Foul Play. A wider network that learned from 2.5 million battles is [right 56% of the time instead of 52%](predicting-opponents.md#do-more-battles-help). The trial on the ladder is [even so far](experiments/2026-12-25-ladder-by-version.md#the-trial-with-predictions), 47 of 58 with it and without it |
| [Calculating sacrifices](experiments/2026-12-25-sacrifices.md) | What can a badly hurt Pokémon still do, and what does giving it up gain? | 407 won, 389 lost, 4 tied |
| [Lessons from losses](lessons.md) | Correct the formula after each lost game | no gain; correcting the general numbers made the bot weaker |
| [Hiding our surprises](experiments/2026-12-24-scouting.md) | Don't give away our own set too early | 253 to 257, and 250 to 282 with wacky teams |
| [Extra time on close turns](experiments/2026-12-24-features-left-off.md) | Think longer when it matters, and look deeper near the end | 84 to 89 |
| [Playing endgames out](experiments/2026-12-24-priority-and-endgames.md) | Near the end, quickly play the position on for ten turns | 199 won, 198 lost, 3 tied |
| [Expecting mistakes](skill.md) | Judge how good the opponent is, and expect errors from weak ones | no gain in three matches |
| [Expecting bold predictions](skill.md) | Prepare for players who predict a lot | helps only against somebody who really does |

## Tried and dropped

| Idea | Result |
| --- | --- |
| [Expect the opponent to repeat old choices](experiments/2026-12-25-old-choices.md) | made the bot weaker: 144 of 300 with it, 186 of 300 without |
| [Play the best three choices out to the end before clicking](experiments/2026-12-25-sacrifices.md#part-3-playing-it-out-before-clicking) | clearly weaker, for example 27 won, 53 lost |
| Trust the prediction of their next move completely | 273 won, 326 lost, 1 tied. It waited for mistakes that never came |
| [Correct the formula with patterns from long games](experiments/2026-12-26-long-games.md) | the patterns are clear, for example status and used-up attacks decide even games, but correcting the formula with them won 962, lost 1,035 and tied 3 |
| [Separate plans for each outcome of the dice](experiments/2026-12-25-luck.md) | 94 to 106 and 102 to 98; 86 to 113 and 1 tie with more time |
| [Choose the next ladder team by the last opponents](experiments/2026-12-26-regulars.md#our-next-team) | no gain: people change teams too |
| [Practice more against a team that beat us](experiments/2026-12-26-regulars.md#more-practice) | no gain: +1.3 points, give or take 1.5 |
| [Copy the teams that beat us](experiments/2026-12-26-strongest-teams.md) | they won 50% in the bot's hands, its own teams 65% |
| The Cresselia master team | 35 of 99 games won, so it had to leave |
| Pick the choice with the best chance to win instead of the most tried one | 48 of 100, no gain |
| [Learn from people what a position is worth](experiments/2026-12-24-human-replays.md) | no gain; the bot's own games teach that better |
| [Tournament teams](experiments/2026-12-24-tournament-data.md) as a second source for the team builder | no measurable gain, but the data is still used |
| [Guess sets from the opponent's playstyle](experiments/2026-12-24-style-guesses.md) | the style alone says too little: about one point of win rate at most. Later we built a wider version, [frameworks](frameworks.md), which looks at the whole plan |
| Choose a team for a known opponent | looked good at first (91 of 150), but a second test didn't confirm it |

## Looked at, but not used

- **The Hellodex damage calculator** (part of the Showdex browser extension). It is built on Smogon's calculator, and our own formula gave the same damage in 39,728 of 39,732 new cases. [Why it wouldn't help](damage-clues.md#which-calculator).
- **alpha-poke**, another bot. Its code is no longer public. A note about one of its losses pointed us to [a similar gap in our own guesses](experiments/2026-12-24-alpha-poke-lessons.md).

## Not finished

- [Searching for the strongest team](meta-teams.md#the-strongest-team-for-the-ladder) against what the ladder plays. The first find won 77%, then 59% in new games, so [nothing is proven yet](experiments/2026-12-26-strongest-teams.md)
- [`oubot run`](run.md), the bot that plays, studies and tests what it learned by itself. The program [works](experiments/2026-12-25-oubot-run.md), but nothing shows yet that it gets stronger that way
- Playing against stall, the [hardest kind of team](experiments/2026-12-26-unseen-teams.md) for the bot
- Testing on the ladder whether the endgame fixes help against the plans that [cost the bot its first ladder games](experiments/2026-12-24-first-ladder-games.md#why-were-seven-games-lost)
- Healing moves, such as Recover, in the long-term plan
