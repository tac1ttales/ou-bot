# 2026-12-24: Remembering opponents, and move advice

## Done

- ou-bot [remembers opponents](../memory.md) between games: their teams, leads and habits. It also recognizes about 900 published teams.
- It chooses its own team with a known opponent in mind.
- Added the [advisor](../advisor.md), a separate program. You paste the battle's text after each turn, and it suggests a move with reasons. It never connects to Showdown.
- Tested [the memory](../experiments/2026-12-24-opponent-memory.md) and [how well the advisor reads a battle](../experiments/2026-12-24-advisor.md).

## Problems

- The battle page's text gives no numbers for healing, poison, burns or entry hazards. The advisor works them out from the rules, and corrects them from the HP on the screen.

## Learned

- With the same six Pokémon as before, the bot guessed 77% of hidden items right, up from 55%. A similar team helped only a little.
- Better guesses again did not clearly win more games.
- Making the bot less predictable made it no stronger, so that stays off.

## Next

- Improve the bot through self-play and from human replays.
- Judge how strong an opponent is during a game.
