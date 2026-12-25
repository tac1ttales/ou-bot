# 2026-12-25: Master teams, and version 2026-12-25.1

## Done

- The bot now plays three [master teams](../masters.md) by default. Each one passed exams of 1,000 battles before and after practicing for 6,000.
- Put everything together as [version 2026-12-25.1](../experiments/2026-12-25-completed-version.md). With its own teams it beat the version on the ladder 126 to 74. With the same teams on both sides it was 168 to 152 with 1 tie, which is about even.
- Every team the bot builds must now [fit together](../meta-teams.md#do-the-six-fit-together). For example, a Pokémon that brings rain needs partners that use it.
- It can [predict the opponent's next move](../predicting-opponents.md) with two small neural networks. This is off until a trial on the ladder.
- The Champions bot had [its first training](../experiments/2026-12-24-champions-training.md): 331 won, 207 lost and 2 tied against the version before.

## Problems

- **Teams that fit together didn't win more.** The new pool lost 110 to 122 against the version on the ladder, and an earlier try lost 86 to 94.
- **One master wasn't good enough.** The Cresselia team passed its exams, but won only 35 of 99 games in the last matches. It left.
- **Trusting the prediction completely made the bot weaker.** It lost 326 of 600. It was waiting for mistakes that its opponent never made. Now it first estimates how careful the opponent is.
- **Our exam was too kind.** Against the teams that people bring, nearly every good team won 70 to 80%, so the exam couldn't tell them apart. Half of it is now against strong teams.

## Learned

- **The gain came from the teams, not from better play.** We only know this because we ran both matches: one with the same teams on both sides, and one where each version brought its own.
- **Trying several things and keeping the best flatters the winner.** We tried four sets of teams. That is why the last match used new battles, and why we still expect a little less than its 63%.
- **A test opponent needs the right weakness.** The prediction looks for human habits. Our bots have none, so matches against them can only show that it does no harm.

## Next

- Play the new version on the ladder.
- Try the prediction in a random half of the ladder games.
