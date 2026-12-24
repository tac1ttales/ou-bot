# 2026-12-24: Project start

## Done

- Set the goal: a bot that reaches the top of Showdown's OU ladder, written in C++.
- Finished a first pass over existing bots. The findings are in the [research notes](../research/existing-bots.md).
- Started on a local Showdown server and the first version of the bot.
- Created this repository, as private, and set up its documentation.
- Wrote the first C++: [`rules.h`](../../include/rules.h), the numbers that differ between Gen 9 OU and Champions OU. All 6,191 test cases match Showdown's simulator. Two wrong values put in on purpose were both caught.
- Settled the [Champions format](../decisions/0004-champions-format.md): 6v6 singles, so Champions OU.
- Got the bot playing complete Champions OU battles on a local server, with Mega Evolution. It won 90 of 100 against a bot that always picks the strongest attack. See the [experiment](../experiments/2026-12-24-champions-baselines.md). The code still has to be merged into the shared core.
- Checked Champions damage against Showdown's simulator. Early runs had mismatches: some were real bugs, now fixed, and others were cases that can't be compared fairly, now left out. The final 6,000 cases all match.

## Learned

- The bots with the highest reported OU results learned by playing against themselves. The best open search bot found, Foul Play, reports a top 100 peak.
- Bots are allowed on the public ladder, but only if registered.
- Since October 20, 2026, bots on the ladder meet only other bots and people who opted in, so rank alone says less than it used to.
- [Champions OU](../champions-ou.md) differs from Gen 9 OU mostly in numbers, so both bots can share one core. Mega Evolution is the largest difference in play.

## Next

- Finish a batch of local Gen 9 OU battles with no crashes or illegal choices.
- Record win rates against simple baseline bots.
- Settle the [approach for the strong bot](../decisions/0003-bot-approach.md).
- Merge the Champions work into the shared core, then bring all the code into this repository.
