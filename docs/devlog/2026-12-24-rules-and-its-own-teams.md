# 2026-12-24: Better rules, and teams of its own

## Done

- Compared the bot's copy of the game with the real Showdown, [turn by turn](../showdown-rules.md). Out of 24,050 turns, 94.3% ended exactly the same. After the fixes it is 99.6%. The new version won 212, lost 170 and tied 3 against the one before.
- The bot now keeps [a pool of its own teams](../experiments/2026-12-24-team-pool.md) and improves them one change at a time. They won 557 of 1,000 against freshly built teams.
- It also [invented two original teams](../experiments/2026-12-24-original-teams.md) that hold up: 550 of 1,000.
- The team builder [knows playstyles](../experiments/2026-12-24-playstyles.md).
- After the ladder losses, the long-term plan learned about [priority moves, and endgames got their own numbers](../experiments/2026-12-24-priority-and-endgames.md).
- Learned the numbers for judging a position again, with the corrected rules, from 18,000 practice battles.
- [Anyone can challenge the bot](../ladder.md#let-anyone-challenge-the-bot) to an unrated game when that is turned on. It hasn't been tried in public yet.

## Problems

- **The bot misread more than we thought.** Before the fixes, it had every detail of the position right in only 46% of cases. Now it is 98%. For example, it forgot that Regenerator heals a Pokémon on the bench.
- **Better predictions didn't win more.** The endgame changes predict the winner clearly better, but the match was 355 to 345. We kept them because the old way was wrong: it ignored moves that go first.

## Learned

- **Load the dice to compare two games.** With random rolls, two correct games still end differently. When both always roll the same, every difference is a mistake.
- **New ideas need time before they are judged.** Earlier, wacky teams were tested right after the first draft, and none was good enough. Improved for six generations first, two were.
- **Work out the most an idea could bring before building it.** Even knowing every hidden set would add 18 points of win rate. Guessing from playstyles closes a twentieth of that gap, so we [didn't build it](../experiments/2026-12-24-style-guesses.md).

## Next

- Play the whole new version against the last download and against Foul Play.
- Play more ladder games with it.
