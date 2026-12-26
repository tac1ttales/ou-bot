# 2026-12-25: Should the bot expect an opponent to repeat old choices?

## Question

The bot remembers what each player did when the same two Pokémon met in earlier games, and expected them to do it
again. Does that help?

## Setup

- **Our bot:** next/ c2e8d6d with the new switch, `--habits yes` against `--habits no`. Both remember the opponent's sets and leads
- **Opponent:** the same bot without any memory
- **Format and teams:** Gen 9 OU, ten pairs of Smogon's sample teams. In a pair, both players always bring the same team
- **Battles planned:** for each pair, 12 games to remember, then 30 with the old choices and 30 without
- **Time per move and hardware:** 0.2 s, one thread, local server on a cloud computer with 4 processor threads. Both kinds ran at the same time

## Result

| | Wins | Losses | Ties | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| Expecting old choices (the bot until now) | 144 | 156 | 0 | 48% (42 to 54) |
| Not expecting them (the new default) | 186 | 114 | 0 | 62% (56 to 67) |

The difference is 14 points, give or take 8. Without the old choices the bot did better with every one of the ten pairs of teams.

Two tests before this one pointed the same way:

| Test | Old choices | Without |
| --- | --- | --- |
| Real bot, 0.06 s, six other pairs of teams | 98-112 (47%) | 132-78 (63%) |
| Our simulator, ten remembered games, sets not remembered | 114-224 (34%) | 175-185 (49%) |

With two remembered games instead of ten, the simulator showed 105-135 (44%). So the more the bot remembered, the worse it played.

## Why

In the bot's saved ladder games, an old choice gave the opponent's real choice a chance of only 33 to 41%, whether the
opponent was a bot or a person (few of the games were against people we met more than twice). But after ten meetings,
the bot built 2 of 3 guesses on old choices alone and stopped looking at everything else the opponent could do.

## What it does not show

- **The gain on the ladder is unknown and probably smaller.** The opponent here was a copy of our bot that always brought the same team.
  With the old choices on, the bot still won 59 of 79 ladder games against the bot it met most, a little more than the ratings predicted.
- Against somebody new nothing changes, because there is nothing to remember yet.
- Expecting the opponent's old **lead** stayed on in both, so we don't know what that is worth.
- The later version with [surprises](../surprises.md) also expects a repeat when the *same position* comes back within one battle. That
  is a different rule, and this test says nothing about it.
