# 2026-12-24: Learning, and ahead of Foul Play

## Done

- ou-bot [beat Foul Play 67 to 33](../experiments/2026-12-24-foul-play-final.md). It was 40 to 60 before learning, and 76 to 74 with the first learned numbers.
- The bot [learns how to judge positions](../training.md) from its own games. A person picked these numbers before.
- Three more features won their matches and are on: a [long-term plan](../game-plan.md), [scouting](../secrets.md), and a [guide learned from 23,472 battles between people](../human-replays.md).
- Decided to [keep the search and learn how it judges positions](../decisions/0006-learn-to-judge-positions.md), instead of starting from a large existing network.
- Games against people and other bots now use 3 seconds per choice, or 8 on the ladder with one game at a time.
- The small neural network also beat Foul Play [67 to 33](../experiments/2026-12-24-foul-play-network.md), the same as without it. It stays off.

## Problems

- **A game lost on time.** With five very long games at once, one ran out of time at turn 222. The cause is [fixed](../experiments/2026-12-24-battle-clock.md), and in a repeat no game had lost on time by about turn 300.
- **Tests that misled.** When both sides could see everything, some features looked much better than they were in real battles. New quick battles hide the sets, as real ones do.
- **A control that saved us.** Predicting the opponent from human data seemed to win 63% of games. A version with no human data won 63% too: the gain came from a change in the search rule.

## Learned

- Twice the thinking time wins about 60% of games between equal bots.
- What a position is worth is better learned from the bot's own games than from people. What people do is still a useful first guess.
- [Most new ideas](../experiments/2026-12-24-features-left-off.md) show no clear gain. They stay in the code, switched off.
- An earlier good result for choosing a team against a known opponent did not hold up in a second test.

## Next

- Test the small neural network at 3 seconds per choice.
- Wait for Showdown's staff to register the bot, then watch its first public game.
