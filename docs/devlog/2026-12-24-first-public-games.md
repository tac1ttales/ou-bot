# 2026-12-24: The first public games

## Done

- Showdown's staff registered the bot, and it played [its first 31 ladder games](../experiments/2026-12-24-first-ladder-games.md): 24 won, 7 lost, rating 1000 to 1379.
- Added a command that [challenges one account](../ladder.md#challenge-one-account) for unrated games, for example against the author of another bot. It has not been used in public yet.
- Saved games now say whether the opponent was a registered bot or not.
- Finished [damage clues](../damage-clues.md): the bot learns about hidden sets from how hard hits land.
- Finished a team builder that [knows playstyles](../experiments/2026-12-24-playstyles.md). It comes with the next version.
- Wrote a page with [every idea and how it did](../ideas.md).
- Looked into [why seven ladder games were lost](../experiments/2026-12-24-first-ladder-games.md#why-were-seven-games-lost). The clearest pattern: the bot is too sure of winning near the end.

## Problems

- **The ladder went quiet.** After 19 of 30 games, the bot seemed to stop without a message. It turned out that it may only have been waiting for an opponent. But while looking, we found two real ways to get stuck:
  - The server dropped the bot's search, and the bot never searched again.
  - The connection died without closing, as when a laptop sleeps. The bot kept waiting on a dead line.

  Both are fixed. The bot now asks the server "are you still there?" when it is quiet, and prints a line after five quiet minutes. In a test, the server froze for 70 seconds in the middle of ten games, and all ten finished.
- **The bot ignored Plates.** Items such as Earth Plate make moves stronger, and the bot didn't count that. Comparing real hits with the formula showed it. That is fixed.

## Learned

- Better guesses don't have to mean many more wins. Damage clues cut the errors in HP and defenses by half or more, and won 53% of 1,440 games.
- When something seems broken, look for every way it could happen, not only the first. The quiet ladder may have been harmless, but the search for it found two real bugs.

## Next

- Test two fixes for the lost ladder games.
- Put the finished parts together and test the whole new version.
- Let anyone challenge the bot to an unrated game.
