# 2026-12-24: Do practicing a team and studying losses make the bot stronger?

## Setup

- **Our bot:** the learned weights with the long-term plan, plus the extra points from practice (`--mastery`)
- **Opponent:** the same bot without `--mastery`
- **Teams:** water_offense, moltres_balance and sand from `teams/mastered`. "Other teams" are real teams from
  tournaments and Smogon's samples. They come from the same list as the opponents in practice, so these
  results can look better than they would against new teams
- **Practice:** 6,000 games per team, in two rounds of 3,000, with the lessons from the lost games
- **Settings:** `--explore 15 --guide 0`, scouting not in use. These are not the bot's current defaults
- **Command for the last match:**

```
./build/oubot arena --vs search --team THREE --vs-team THREE --games 600 --parallel 2 --threads 1 \
  --ms 100 --explore 15 --guide 0 --mastery data/mastery/gen9ou --vs-mastery off --seed 505
```

`THREE` is a folder with the three team files.

## Results in our simulator

The gain is the difference between playing with and without the extra points, in points of win rate. The
number in brackets is its standard error: a gain below twice that number can be luck.

| Practiced | Tested | Other teams, without and with mastery | Gain | Practiced teams on both sides |
| --- | --- | --- | --- | --- |
| Everything visible | Everything visible, 1,024 steps | 55.9% to 62.2% | +6.2 (2.3) | 54.8% |
| Everything visible | Everything visible, 8,192 steps | 55.2% to 61.4% | +6.2 (3.8) | 51.9% (2.8) |
| Everything visible | Hidden sets, 4,096 steps | 54.6% to 57.7% | +3.1 (2.6) | 52.9% (2.0) |
| Hidden sets | Hidden sets, 4,096 steps | 53.4% to 54.8% | +1.4 (2.0) | 54.4% (1.6) |

## Results on the Showdown server

| Practiced | Match | With mastery | Win rate (95% interval) |
| --- | --- | --- | --- |
| Everything visible | Same three teams on both sides, 200 ms | 206 won, 194 lost | 51.5% (47 to 56%) |
| Everything visible | Against 345 real teams, 100 ms | 122 won, 123 lost. Without mastery: 115 won, 121 lost | 49.8% against 48.7% |
| Hidden sets | Same three teams on both sides, 100 ms | 314 won, 286 lost | 52.3% (48 to 56%) |

There were no ties and no refused choices in the first and third match. The second match was stopped before its
planned end because it showed no gain, so read it with care.

## Lessons from losses

These were tested apart from mastery. The results are in [lessons.md](../lessons.md). Correcting the general
weights made the bot weaker (46.1% of 2,000 games). Inside one team's practice, lessons improved the
prediction of who wins a little. We have not played a match with and without lessons alone.

## What it means

Practice clearly helps when both sides see everything. With hidden sets, what is left is small: every match came
out slightly above even, but none of them rules out luck. The third match would have needed about 324 wins
in 600 to do that. So `--mastery` and `--lessons` stay off by default.

The practiced points do predict winners better on the games kept aside (0.4847 before and 0.4600 after for
moltres_balance, for example). Better predictions of the winner did not turn into clearly better play.

## What it does not show

- How it does against teams it never practiced against, except for three early tests with everything visible, older
  weights and 800 pairs of games each: +3.2, +2.1 and +4.8 points (2.2 each).
- Whether mastery helps with the bot's current defaults (`--guide 30`, `--scout 8`, `--explore 30`).
- Whether it helps against a different bot. The opponent was always our own search.
- Which of the two, the open or the hidden practice, is better. The difference is smaller than the noise.
- How it does with the stall team. That one has not been practiced yet.
