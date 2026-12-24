# 2026-12-24: Should the bot rely on strong teams?

## Setup

- **Question:** does the bot win more when it builds only strong teams, instead of three strong and three wacky ones? And how often is a wacky team good enough to join them?
- **New teams:** `--style best`, 30 teams from seeds 1 to 5
- **Old teams:** `--style mix` before this change, 30 teams from the same seeds
- **Both sides:** our search bot, 0.1 seconds per move, one thread, hidden sets, on a local Showdown server
- **Seats:** half of the games from each side
- **Format:** `gen9ou`
- **Hardware:** a cloud computer with 4 processor cores

## Result

| New teams against | Won | 95% range |
| --- | --- | --- |
| the old mix | 293 of 500, 58.6% | 54% to 63% |
| ... its wacky teams | 169 of 260, 65.0% | 59% to 71% |
| ... its strong teams | 124 of 240, 51.7% | 45% to 58% |
| 27 teams that tournament players published | 218 of 400, 54.5% | 50% to 59% |
| Smogon's 20 sample teams | 221 of 400, 55.3% | 50% to 60% |
| the four teams in `teams/mastered`, played without `--mastery` | 244 of 400, 61.0% | 56% to 66% |

No choice was refused and no game failed.

The best wacky team of each of the five builds played 400 new practice battles, and so did the strong
teams. It won 48% to 58%, while the best strong team won 60% to 68%. So none of the five joined.

## What it means

The bot should rely on strong teams. The whole gain comes from leaving out the wacky ones. The new
build also tries 48 drafts instead of 16, but that shows no gain of its own.

## What it does not show

- **That built teams are better than those of good players.** The builder practises against the
  tournament and sample teams, which flatters it.
- **That wacky teams never work.** Five builds are few, and in an earlier test against sample teams
  wacky teams did about as well as strong ones (226 and 230 of 400).
- **How the teams do against people.** Our bot played both sides.
