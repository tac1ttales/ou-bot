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
| More thinking time | 3 seconds per choice, or 8 on the ladder | twice the time wins about 60% |

## On, but the gain is not proven

| Idea | In plain words | Result |
| --- | --- | --- |
| [Remembering opponents](experiments/2026-12-24-opponent-memory.md) | Use what we saw in earlier games against them | 232 of 400 with it, 211 of 400 without |
| [Ladder statistics for guesses](experiments/2026-12-24-guessing-and-tera.md) | Guess sets from what people really use | better guesses, but 106 of 200 games |
| [Terastallizing later](experiments/2026-12-24-guessing-and-tera.md) | Save it for when it matters | 113 of 200 |

## Finished, and coming with the next version

These are finished, but not in the code here yet.

| Idea | In plain words | Result |
| --- | --- | --- |
| [Playstyles](experiments/2026-12-24-playstyles.md) | Build teams for every style, and practice against each as often as people bring it | 538 of 1,000, probably a small gain |
| Better guesses for unusual Pokémon | Handle Pokémon that are faster than their usual sets, or have no known sets | wrong speed guesses nearly gone in a check; no battles yet |

## Off: it didn't prove itself

| Idea | In plain words | Result |
| --- | --- | --- |
| [Neural network](network.md) | Judge positions with a small network instead of the formula | 1,496 to 1,311 against our own bot, but [no better against Foul Play](experiments/2026-12-24-foul-play-network.md) |
| [Second network](experiments/2026-12-24-move-network.md) | Learn by itself which moves to look at first | 1,521 to 1,471 against the guide from people |
| [Mastered teams](experiments/2026-12-24-mastery-and-lessons.md) | Practice a few teams a lot | 314 to 286 |
| [Lessons from losses](lessons.md) | Correct the formula after each lost game | no gain; correcting the general numbers made the bot weaker |
| [Hiding our surprises](experiments/2026-12-24-scouting.md) | Don't give away our own set too early | 253 to 257, and 250 to 282 with wacky teams |
| [Extra time on close turns](experiments/2026-12-24-features-left-off.md) | Think longer when it matters, and look deeper near the end | 84 to 89 |
| [Expecting mistakes](skill.md) | Judge how good the opponent is, and expect errors from weak ones | no gain in three matches |
| [Expecting bold predictions](skill.md) | Prepare for players who predict a lot | helps only against somebody who really does |

## Tried and dropped

| Idea | Result |
| --- | --- |
| Pick the choice with the best chance to win instead of the most tried one | 48 of 100, no gain |
| [Learn from people what a position is worth](experiments/2026-12-24-human-replays.md) | no gain; the bot's own games teach that better |
| [Tournament teams](experiments/2026-12-24-tournament-data.md) as a second source for the team builder | no measurable gain, but the data is still used |
| Choose a team for a known opponent | looked good at first (91 of 150), but a second test didn't confirm it |

## Looked at, but not used

- **The Hellodex damage calculator** (part of the Showdex browser extension). It is built on Smogon's calculator, and our own formula gave the same damage in 39,728 of 39,732 new cases. [Why it wouldn't help](damage-clues.md#which-calculator).
- **alpha-poke**, another bot. Its code is no longer public. A note about one of its losses pointed us to a similar gap in our own guesses, which is the last row under "coming with the next version".

## Not finished

- A lasting pool of the bot's own teams that improves with small, tested changes
- Using the opponent's playstyle to guess their sets
- Two fixes for [what went wrong in the lost ladder games](experiments/2026-12-24-first-ladder-games.md#why-were-seven-games-lost), such as being too sure of winning near the end
