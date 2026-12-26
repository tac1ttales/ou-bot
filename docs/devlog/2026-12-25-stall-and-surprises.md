# 2026-12-25: Stall, surprises, and version 2026-12-25.2

## Done

- The bot learned to [play stall](../stall.md), and two stall teams joined its [master teams](../masters.md). There are five now.
- When a move doesn't do what it should, the bot [looks for the reason](../surprises.md) in the same game. Before, it could make the same mistake again and again.
- It [expects the opponent's Terastallization](../tera.md) much better: which type, which Pokémon, and when.
- Checked [Roost, Levitate and Air Balloon](../experiments/2026-12-25-roost-levitate-balloon.md) against the real Showdown, with 21,442 turns made for it. The common cases were nearly right. Gravity and rare mixtures were not, and now they are.
- The bot [updates its data by itself](../meta-teams.md#staying-up-to-date) when it is a week old, and replaces teams that get [banned](../experiments/2026-12-25-pretend-ban.md).
- While it plays rated games in public, it now keeps [a place free for challengers](../ladder.md#let-anyone-challenge-the-bot).
- Put it all together as [version 2026-12-25.2](../experiments/2026-12-25-second-update.md): 143 won, 108 lost with its own teams against the version before, and 123 to 114 with the same teams.

## Problems

- **25 Nuzzles into a Covert Cloak.** The bot lost three ladder games to the same Hatterene. It never asked itself why nothing got paralyzed.
- **A wrong memory.** After a Trick, the bot saved our own Choice Scarf as the opponent's item. In the next game it believed that Hatterene was locked into one move, and said it would win 99% of the time while it was losing.
- **Remembering made it weaker.** The bot expected opponents to repeat what they did in earlier games. Against an opponent it had met 12 times, it won 144 of 300 with that and 186 of 300 without.
- **Sacrifices are still a weak spot.** With badly hurt Pokémon it chose well in only 10 of 19 clear positions. The new calculation didn't win more games, so it is off.

## Learned

- **More information can hurt.** An old choice is a weak hint. Used too strongly, it hides everything else the opponent could do.
- **Fixing a mistake doesn't always show in the results.** Most of today's fixes are for rare moments. They are right, but a few hundred games can't show the difference.
- **Our own bot may be bad at beating stall.** The stall teams won many of these battles, but strong people know how to break them. The ladder has to show how good they are.

## Next

- Play version 2026-12-25.2 on the ladder.
- Go on with [the trial of the predictions](../experiments/2026-12-25-ladder-by-version.md#the-trial-with-predictions).
