# 2026-12-24: Getting ready for the ladder

## Done

- ou-bot can [play rated games](../ladder.md). It has only done so on a local copy of the public setup, never on the public server.
- Every game can be saved with its result, ratings, what the opponent showed, and each decision. That is meant for training and for predicting sets later.
- Tested [three changes to how it plays](../experiments/2026-12-24-guessing-and-tera.md) and kept two.
- Split the code that talks to the server into smaller files: the connection, the login, one battle, and saving games.

## Problems

- **Challenges that seemed to be ignored.** The bot did not accept the project owner's challenge. The likely cause is that Showdown's challenge box starts on Random Battle, and the bot silently ignored every format except its own. It now explains why it refuses.
- **Early Terastallizing.** The bot often used it in the first turns for little gain. It now values keeping it more.

## Learned

- A change can make guesses more accurate without clearly winning more games.
- The match against Foul Play ended 20 to 30 again, so today's changes made no visible difference there.

## Next

- Register the bot with Showdown's staff, then watch its first public game.
