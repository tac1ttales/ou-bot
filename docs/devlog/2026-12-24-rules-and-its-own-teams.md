# 2026-12-24: Better rules, and teams of its own

## Done

- Compared the bot's copy of the game with the real Showdown, [turn by turn](../showdown-rules.md). Out of 24,050 turns, 94.3% ended exactly the same. After the fixes it is 99.6%. The new version won 212, lost 170 and tied 3 against the one before.
- The bot now keeps [a pool of its own teams](../experiments/2026-12-24-team-pool.md) and improves them one change at a time. They won 557 of 1,000 against freshly built teams.
- It also [invented two original teams](../experiments/2026-12-24-original-teams.md) that hold up: 550 of 1,000.
- The team builder [knows playstyles](../experiments/2026-12-24-playstyles.md).
- After the ladder losses, the long-term plan learned about [priority moves, and endgames got their own numbers](../experiments/2026-12-24-priority-and-endgames.md).
- Learned the numbers for judging a position again, with the corrected rules, from 18,000 practice battles.
- Tested everything together. [The complete version](../experiments/2026-12-24-complete-version.md) beat the afternoon version 228 to 166 with the same teams, and 277 to 114 with its own. Against Foul Play it won 71 and lost 29.
- `ladder` goes back to its running games after an accidental stop, and saved games say which version played them.
- In public games, the bot sometimes [waits a moment before it clicks](../ladder.md#waiting-before-it-clicks). That is for looks, not strength.
- [Anyone can challenge the bot](../ladder.md#let-anyone-challenge-the-bot) to an unrated game when that is turned on. It hasn't been tried in public yet.

## Problems

- **The bot misread more than we thought.** Before the fixes, it had every detail of the position right in only 46% of cases. Now it is 98%. For example, it forgot that Regenerator heals a Pokémon on the bench.
- **Better predictions didn't win more.** The endgame changes predict the winner clearly better, but the match was 355 to 345. We kept them because the old way was wrong: it ignored moves that go first.
- **It thought its own Aurora Veil was bad.** The number came from only 42 of 932,294 practice positions. Because it disliked the move, it never used it, so it never learned better. [Battles made for it](../experiments/2026-12-24-aurora-veil.md) fixed that.
- **A hidden battle was lost.** When an opponent hid the battle, its name changed, and the bot left and lost on time. Now it plays on.

## Learned

- **A learned number is only as good as what the bot has seen.** Rare moves need practice of their own.
- **Load the dice to compare two games.** With random rolls, two correct games still end differently. When both always roll the same, every difference is a mistake.
- **New ideas need time before they are judged.** Earlier, wacky teams were tested right after the first draft, and none was good enough. Improved for six generations first, two were.
- **Work out the most an idea could bring before building it.** Even knowing every hidden set would add 18 points of win rate. Guessing from playstyles closes a twentieth of that gap, so we [didn't build it](../experiments/2026-12-24-style-guesses.md).

## Next

- Play more ladder games with it.
