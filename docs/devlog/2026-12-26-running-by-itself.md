# 2026-12-26: A bot that runs itself, and version 2026-12-26.1

## Done

- One command, [`oubot run`](../run.md), now does everything: it plays rated games, accepts challenges, studies between them, tests what it learned, and writes a report. `oubot undo` takes a change back.
- The bot [sees through Zoroark's disguise](../disguise.md).
- It knows [every Pokémon, move, item and ability](../experiments/2026-12-26-stage-abilities.md) of the main games. What is allowed right now is a separate list, which the weekly update refreshes.
- It knows [strong team styles](../team-styles.md) such as terrains, Regenerator and hazard stacking, and can build teams around them. A Regenerator team is the [sixth master team](../experiments/2026-12-24-master-teams.md#a-sixth-master-regenerator).
- When it is ahead, it [stops going in circles](../luck.md#going-in-circles) instead of accepting a tie.
- The network that predicts opponents learned from 2.5 million battles, and is [right 56% of the time instead of 52%](../predicting-opponents.md#do-more-battles-help). It isn't in this repository, because the collection of battles states no license.
- Put it all together as [version 2026-12-26.1](../experiments/2026-12-26-unseen-teams.md). All 41 tests pass. In a long unattended run it finished 16 games and lost none on time.

## Problems

- **The new version isn't stronger.** With the same teams on both sides it won 50 and lost 51 against 2026-12-25.2. Before the last pieces went in, it was 85 to 81, and 79 to 81 with 3 ties when each brought its own teams.
- **Stall is the hardest opponent.** The bot ran out of moves in games of 300 turns and more, after being too hopeful.
- **"100% sure", and lost.** A poisoned Clefable with 2% HP lost no HP for hundreds of turns. The bot never concluded that it had Magic Guard. Now it does.
- **Five Close Combats into a disguised Zoroark.** Nothing happened each time, and the bot learned nothing from it.
- **A test of the wrong program.** One match used a program put together from old and new parts. We threw its results away and now use a fresh build folder for every test.

## Learned

- **Playing it safe isn't free.** The search already counts critical hits and misses. Paying extra to avoid them made the bot no better.
- **More rounds of learning add little.** The networks win more with 20 ms per choice, but with more time the search finds the same things alone.
- **Test against teams the bot has never seen.** Strong players bring new teams all the time, so every new version now plays against such teams.

## Next

- Play better against stall.
- See on the ladder how version 2026-12-26.1 does against people.
