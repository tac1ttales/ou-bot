# 2026-12-24: Do practicing a team and studying losses make the bot stronger?

## Setup

- **Our bot:** the learned weights with the long-term plan, plus the extra points from practice (`--mastery`)
- **Opponent:** the same bot without `--mastery`
- **Teams:** water_offense, moltres_balance and sand from `teams/mastered`. "Other teams" are real teams from
  tournaments and Smogon's samples. They come from the same list as the opponents in practice, so these
  results can look better than they would against new teams
- **Practice:** 6,000 games per team, in two rounds of 3,000, with the lessons from the lost games
- **Settings:** `--explore 15 --guide 0` and no scouting, unless a table says otherwise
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

## Teams it never met, and lessons on their own

Here practice used one half of the real teams (464) and the test the other half (450). Both played with
hidden sets, scouting (`--scout 8`) and `--explore 30`. Practice took 512 steps per choice, the test 2,048.
Every test battle was played three times, with the same opponent: without practice, with practice only,
and with practice and the lessons from its losses.

| Team | Without practice | Practice, no lessons | Practice and lessons | Gain from practice | Gain from lessons |
| --- | --- | --- | --- | --- | --- |
| stall | 62.7% | 68.2% | 68.5% | +5.5 (1.8) | +0.3 (1.7) |

## Results on the Showdown server

| Practiced | Match | With mastery | Win rate (95% interval) |
| --- | --- | --- | --- |
| Everything visible | Same three teams on both sides, 200 ms | 206 won, 194 lost | 51.5% (47 to 56%) |
| Everything visible | Against 345 real teams, 100 ms | 122 won, 123 lost. Without mastery: 115 won, 121 lost | 49.8% against 48.7% |
| Hidden sets | Same three teams on both sides, 100 ms | 314 won, 286 lost | 52.3% (48 to 56%) |
| Hidden sets | The same with the bot's default settings, 200 ms, 200 games from each side | 196 won, 204 lost | 49% (44 to 54%) |
| Hidden sets, against half of the teams | Stall against the 311 different teams it never met, default settings, 150 ms | 282 won, 112 lost, 6 tied. Without mastery: 233 won, 157 lost, 10 tied | 71% against 60% |

There were no ties and no refused choices in the first, third and fourth match. In the first three, the side with
mastery was always listed first, which may be a small advantage. The second match was stopped before its
planned end because it showed no gain, so read it with care.

## Lessons from losses

Correcting the general weights with them made the bot weaker (46.1% of 2,000 games), so they only
correct what it knows about one practiced team. There they improved the prediction of who wins a little
([lessons.md](../lessons.md)), but in battles they added nothing we can see: +0.3 points (1.7) for stall.

## What it means

- **It depends on the team.** The stall team clearly plays better after practice, also against teams it never
  met. On the server the difference was 12 points, with a standard error of 3. It wins by patience, and the general weights come from all kinds of teams.
- For the other three together no server match showed a gain.
- **Lessons from losses** have not made the bot win more.
- Battles where both sides see everything overstate the gain.
- The practiced points predict winners better on the games kept aside (0.4847 before and 0.4600 after for
  moltres_balance, for example). That alone did not turn into clearly better play.

`--mastery` and `--lessons` are off by default.

## What it does not show

- Whether it helps against a different bot. The opponent was always our own search.
- Why stall gains more. Patience is our guess, not something we measured.
