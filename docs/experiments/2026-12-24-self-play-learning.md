# 2026-12-24: Can the bot learn to judge positions from its own games?

## Setup

- **Change:** the 41 numbers that say what a position is worth used to be picked by hand. Now
  `oubot train` finds them from practice games ([how it works](../training.md)).
- **Training used:** 20,000 practice games inside our own simulator, under 8 minutes on 4 processor threads.
- **Format and teams:** Gen 9 OU, Smogon's sample teams and tournament teams on both sides.
- **Hardware:** a cloud computer with 4 processor threads, one search thread per bot.

## Result

| Match | Wins | Losses | Ties | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| Learned against hand-picked, simulator, 4,096 steps per choice | 485 | 313 | 2 | 61% (57 to 64) |
| Learned against hand-picked, local server, 0.2 s per choice | 167 | 131 | 2 | 56% (50 to 62) |
| Learned against Foul Play, 0.3 s per choice, first match | 27 | 23 | 0 | 54% (40 to 67) |
| Learned against Foul Play, same settings again | 49 | 51 | 0 | 49% (39 to 59) |
| Before learning, against Foul Play, two matches | 40 | 60 | 0 | 40% (31 to 50) |

No choice was refused in these matches.

## What it means

Learning helped: every comparison points the same way. Against Foul Play the bot went from probably
behind to about even, 76 won and 74 lost in total. It took far fewer games than bots that learn with
large neural networks.

## What it does not show

- The matches before and after learning were played hours apart, not side by side.
- Foul Play may get up to twice the time on some of its choices.
- Nothing here was played against people.

# Does more thinking time help?

Yes, clearly. In the simulator, a bot with twice the search steps won 238, lost 160 and tied 2 (2,000
against 4,000 steps) and won 95, lost 64 and tied 1 (8,000 against 16,000). A choice of 0.3 seconds
is about 15,000 to 30,000 steps for each guess of the hidden sets.

| Steps | Same choice as after 1,000,000 steps | Win chance given up |
| --- | --- | --- |
| 1,000 | 57% | 0.7 points |
| 4,000 | 69% | 0.5 points |
| 16,000 | 74% | 0.3 points |
| 64,000 | 82% | 0.3 points |
| 256,000 | 88% | 0.1 points |

So the bot does change its mind when it thinks longer, less and less often. That is why games against
people and other bots now use 3 seconds per choice, unless the battle clock runs low.

Thinking longer on close turns, paid for by stopping early on obvious ones (`--pace yes`), did not
help: 84 won and 89 lost at 0.2 seconds. It is off by default.
