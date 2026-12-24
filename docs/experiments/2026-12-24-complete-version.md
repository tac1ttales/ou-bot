# 2026-12-24: The complete version against the one before it

## Question

Many changes went in since version 057adcf, the download of the afternoon: damage reading, better guesses
at sets, priority moves in the plan, endgame weights, closer battle rules and a pool of the bot's own teams.
Each was tested alone. Does the whole thing win more?

## Setup

- **New:** version 3d8c0cb (the skill match started a little earlier, on b4d0eb7, which plays the same way)
- **Old:** version 057adcf
- Local Showdown server, 0.2 s per choice, one thread each, no memory of opponents, both seats
- **Skill match:** both sides draw a random team from the same 20 Smogon sample teams, so only the play differs
- **Real-battle match:** each version brings its own teams, as on the ladder. New: its pool. Old: the teams it builds at the start

Both matches were planned longer and stopped when the computer was needed for the next test, not because of the score.

## Result

| Match | Won | Lost | Win rate | Likely range (95%) |
| --- | --- | --- | --- | --- |
| Skill, same teams | 228 | 166 | 57.9% | 53 to 63% |
| Own teams | 277 | 114 | 70.8% | 66 to 75% |

Against [Foul Play](../foul-play.md), a strong bot by somebody else, version 5ff71f2 won **71 and lost 29** of 100 games (0.3 s per choice,
Smogon sample teams for both). The version of that morning won 67 to 33 with the same settings. The likely range is 61 to 79%, so
this shows that it is still ahead, but not that it does better against Foul Play than before.

## What it means

The new version **plays better**, and its teams add even more. A match with equal teams is the fair test of skill.
The match with own teams shows what to expect from the whole package.

## What it does not show

- The old version drew its teams from what it built at the start of each run, only two sets of them.
- People play differently from our own bot. The ladder decides.
