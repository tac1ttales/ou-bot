# 2026-12-24: Which new parts help when the sets are hidden?

## Why this test

Tests in which both sides see everything were misleading. There, the plan with less exploring won 254
of 400 battles. On the server, where sets are hidden, the plan, less exploring and the human replays
together only drew with the version before: 104 won, 105 lost, 2 tied. So we built quick
battles in our own simulator in which each side has to guess the other's sets.

## Setup

- **Our bot on both sides**, 0.08 s per choice, one thread each.
- **Every battle draws its settings at random for each side.** That way one series of battles
  measures all parts at once, also in combination, instead of one long match for each.
- **Teams:** Smogon's sample teams and tournament teams, swapped between the sides.
- **The numbers** come from a logistic regression: how much more often does a side win with this part,
  when everything else is equal?

## Result

First series, 600 battles:

| Part | Wins against the same bot without it |
| --- | --- |
| Long-term plan | 55.1% ± 5.6 |
| Exploring 0.30 instead of 0.15 | 53.6% ± 5.7 |
| Human replays, strength 30 | 53.6% ± 7.0 |
| Human replays, strength 60 | 52.2% ± 6.8 |
| 8 guesses at their team instead of 4 | 50.2% ± 5.7 |

Second series, 357 battles, after scouting was added:

| Part | Wins against the same bot without it |
| --- | --- |
| Scouting, 8 teams | 63.7% ± 8.0 |
| Human replays, strength 30 | 60.8% ± 7.4 |
| Long-term plan | 55.4% ± 7.9 |
| Exploring 0.45 instead of 0.30 | 46.6% ± 7.7 |

In the second series, the side listed first won 58.8%, although both are drawn the same way. That
is more than luck should give, and we have not found a reason. It doesn't favour any part.

Then all three together on the local server, against last night's version (first learned weights, no
plan, no replays, no scouting): 0.2 s per choice, one thread each, Smogon's sample teams on both sides.

| Wins | Losses | Ties | Crashes or illegal choices | Win rate (95% interval) |
| --- | --- | --- | --- | --- |
| New version first: 64 | 27 | 0 | 0 | 70% (60 to 79) |
| New version second: 69 | 50 | 0 | 0 | 58% (49 to 66) |
| **Together: 133** | **77** | 0 | 0 | **63% (57 to 70)** |

The bot listed first in the arena may have an advantage, so we played it from both places. We planned
300 and 120 battles and stopped after 91 and 119, because the computer was needed for other
tests. Stopping early makes a lead look a little bigger than it is. The second match ran while
the battle clock test used the same processor.

## What it means

Scouting, the replays and the plan are now on. Exploring stays at 0.30.

## What it does not show

- Which part gains what at 3 seconds per choice, the setting for real games.
- How the bot does against people.
