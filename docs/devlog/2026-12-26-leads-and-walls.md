# 2026-12-26: Leads, walls, and version 2026-12-26.2

## Done

- The bot [learns about leads](../memory.md#learning-from-its-own-leads) from one ladder game to the next: it avoids one that did worse against a team than expected.
- When it predicts opponents, it now [studies players it has met ten times or more](../predicting-opponents.md#does-it-read-each-kind-of-opponent-well).
- Fixed two mistakes [against walls](../experiments/2026-12-26-walls.md): it hardly considered Trick, and it trusted boosts that Unaware ignores.
- A [faster build](../local-server.md#a-faster-build) looks at about a third more positions in the same time.
- A [hyper offense team with Moltres](../experiments/2026-12-24-master-teams.md#hyper-offense-takes-the-regenerator-place-26-december) replaced the Regenerator team among the masters, because that one lost to stall.
- The bot can [search for a stronger team](../meta-teams.md#the-strongest-team-for-the-ladder) against what it really meets on the ladder.
- Put it all together as [version 2026-12-26.2](../experiments/2026-12-26-unseen-teams.md#version-2026-12-262). All 43 tests pass.

## Problems

- **Not proven stronger, again.** Against 2026-12-26.1 it won 83, lost 75 and tied 1 with the same teams, and won 90, lost 77 and tied 2 with its own. Against 30 strong teams it had never seen, both versions won 67% when they played at the same time.
- **With its own teams it was behind at first**, 43 to 50 with 1 tie, before the Moltres team came in.
- **A lucky team.** The first team from the new search won 77% of its first match and 59% of the next one.
- **Former master teams kept playing.** After an update, their old files stayed behind and the bot still used them. Now it only plays the teams on the list.
- **A test needed a file that isn't in the repository.** The new test for regular opponents crashed without the prediction networks. Now it starts with an empty network.
- **Patterns that didn't help.** [38,035 long battles between people](../experiments/2026-12-26-long-games.md) show clearly what decides them, but teaching that to the bot won nothing.

## Learned

- **The best of many is partly lucky.** Pick a winner in one match, then judge it only by new games.
- **A strong opponent's team isn't the secret.** Teams that beat the bot won only half of their games in its hands.
- **Being right about a position doesn't have to win more games.** The fixes against walls are correct, but the results stayed even.

## Next

- See who runs out of moves first. That is the largest mistake left against stall.
- See on the ladder how version 2026-12-26.2 does.
