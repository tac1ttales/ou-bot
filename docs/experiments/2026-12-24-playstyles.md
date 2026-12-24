# 2026-12-24: Do teams get better when the builder knows about playstyles?

> **Coming with the next version.** This is finished and tested, but the code in this repository does not have it yet.

## Setup

- **Question:** the builder now drafts teams for every playstyle and practises against as many teams of each style as people bring. Does that win more?
- **New teams:** 30 teams from seeds 1 to 5, `--style best`
- **Old teams:** 30 teams from the same seeds, made by the version before (strong teams only, no playstyles)
- **Both sides:** our search bot, 0.1 seconds per move, one thread, hidden sets, on a local Showdown server
- **Seats:** half of the games from each side
- **Format:** `gen9ou`
- **Hardware:** a cloud computer with 4 processor cores

## Result

The new teams won 538 of 1,000, 53.8% (95% range: 51% to 57%). No choice was refused and no game failed.

By playstyle, in the same games:

| Style | New teams | Won | Old teams | Won |
| --- | --- | --- | --- | --- |
| hyper offense | 8 | 176 of 295, 60% | 3 | 56 of 85, 66% |
| balance | 12 | 225 of 409, 55% | 10 | 167 of 386, 43% |
| bulky offense | 5 | 60 of 119, 50% | 9 | 141 of 292, 48% |
| stall | 4 | 65 of 147, 44% | 0 | |
| rain | 1 | 12 of 30, 40% | 8 | 98 of 237, 41% |

## What it means

Probably a small gain. Much of it seems to come from rain. The old builder often added Pelipper,
which brings rain, to teams that had no use for rain. Those teams did badly. Now only drafts that
aim for rain may do that.

## What it does not show

- **That the gain holds for other builds.** Thirty teams on each side are few, and games with the
  same team are not independent. So the real range is wider than the one above.
- **Which style is best for our bot.** The numbers per style depend on a handful of teams.
- **How the teams do against people.** Our bot played both sides.

## Which styles do people play?

We counted 23,330 public battles from November 14 to December 24, 2026:

| Style | Everyone | Strong players | Extra wins in 100 battles | Luck alone |
| --- | --- | --- | --- | --- |
| bulky offense | 25.3% | 31.8% | -0.5 | 0.8 |
| balance | 29.2% | 27.0% | -1.4 | 0.8 |
| hyper offense | 24.7% | 24.1% | +1.6 | 0.8 |
| stall | 5.3% | 10.1% | -5.2 | 1.7 |
| sun | 6.2% | 3.8% | +0.7 | 1.4 |
| snow | 3.9% | 0.9% | +2.9 | 1.8 |
| rain | 3.4% | 0.8% | +1.9 | 1.7 |
| sand | 2.0% | 1.4% | +3.4 | 2.4 |

- **Strong players** are rated 1700 or higher, or played in a tournament.
- **Extra wins** compares the result with what both ratings predict. Without that, a style that good players like would look strong by itself.
- **Luck alone** is how far that number usually moves by chance. Only stall's result is clearly more than luck.
- One player counts for at most 5 battles per style. At first snow looked very strong, but a third of its battles came from four people.
