# 2026-12-24: Project start

## Done

- Set the goal: a bot that reaches the top of Showdown's OU ladder, written in C++.
- Finished a first pass over existing bots. The findings are in the [research notes](../research/existing-bots.md).
- Started on a local Showdown server and the first version of the bot. Nothing has been measured yet.
- Created this repository, as private, and set up its documentation.

## Learned

- The bots with the highest reported OU results learned by playing against themselves. The best open search bot found, Foul Play, reports a top 100 peak.
- Bots are allowed on the public ladder, but only if registered.
- Since October 20, 2026, bots on the ladder meet only other bots and people who opted in, so rank alone says less than it used to.

## Next

- Finish a batch of local battles with no crashes or illegal choices.
- Record win rates against simple baseline bots.
- Settle the [approach for the strong bot](../decisions/0003-bot-approach.md).
- Look into a Pokémon Champions bot.
