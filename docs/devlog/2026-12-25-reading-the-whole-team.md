# 2026-12-25: Reading the whole team, and two misreadings

## Done

- The bot now [reads the plan of the opponent's whole team](../frameworks.md), such as Sticky Web, rain or stall. It does this at team preview and again every turn, and guesses hidden sets to match.
- It [counts moves that run out](../experiments/2026-12-24-power-points.md) when it judges a position.
- A third series against [Kakuna](../experiments/2026-12-24-kakuna.md): 72 won, 28 lost. It was 69 to 31 before, so about the same.
- Went through [55 more ladder games](../experiments/2026-12-25-more-ladder-games.md): 42 won, 13 lost.
- Every saved game and every log now says which version played.

## Problems

- **The whole program could stop.** Revival Blessing brings a fainted Pokémon back. When that was the opponent's last one, the bot still thought it was knocked out. It had nobody left to play against, and crashed. A test match found it after about 1,900 battles.
- **Fire into Flash Fire, twice.** Showdown announces this ability in more than one way, and the bot only understood one of them.
- **Better guesses didn't win more.** The bot now gets hidden items right 57% of the time instead of 48%, but won 993 and lost 1,005 against itself without that.

## Learned

- **Long test matches find rare bugs.** The crash needs one rare move at one exact moment. A match of a hundred games would probably have missed it.
- **Write the test first.** For both mistakes there is now a test that fails on the old code and passes on the new.
- **Knowing more is not the same as winning more.** Guessing *every* set right was worth 18 points of win rate, so a small step closer is worth one or two. That is too little to see even in 2,000 games.

## Next

- Teams that fit together better, with fewer repeated Pokémon.
- Finish [predicting the opponent's next move](../predicting-opponents.md).
- The lone Pokémon that heals and gets sturdier.
