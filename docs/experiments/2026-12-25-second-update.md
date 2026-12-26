# 2026-12-25: Version 2026-12-25.2 against 2026-12-25.1

## Question

Many parts changed at once: two stall teams, better Tera reading, noticing moves that don't work, Light Clay, Unaware, used-up
moves and fresher data. Is the whole thing stronger than the version on the ladder, which had won 42 of 55 games there?

## Setup

- Local Showdown server, 0.2 s per choice, one thread each, no memory of opponents, both seats
- **Skill match:** both sides draw a random team from the same 20 Smogon sample teams, so only the play differs
- **Real-battle match:** each version brings its own master teams. New: five, two of them stall. Old: three

## Result

| Match | Won | Lost | Win rate | Likely range (95%) |
| --- | --- | --- | --- | --- |
| Skill, same teams | 123 | 114 | 52% | 46 to 58% |
| Own teams | 143 | 108 | 57% | 51 to 63% |

Both were planned for 600 games and stopped earlier. How the new version's teams did in the second match:

| Team | Won |
| --- | --- |
| Stall with Hydrapple | 39 of 51 |
| Stall with Dondozo | 36 of 51 |
| Zamazenta and Ting-Lu | 26 of 50 |
| Great Tusk and Raging Bolt | 25 of 51 |
| Zamazenta and Suicune | 17 of 48 |

An earlier match, with only one stall team and without the Tera, stall and failed-move changes, ended 132 to 125. So more stall is what changed most.

## What it means

- **The play is about as strong as before.** The new parts fix real mistakes, but they come up too rarely to show in 237 games.
- **The stall teams bring the gain,** at least against our own bot.

## What it does not show

- **Our bot may be bad at beating stall.** Strong people know how to do it, so the ladder can turn out differently.
- The Suicune team looks weak here, but it won 14 of 17 on the ladder. That is why it stays.
- After these matches we added two more tested changes: better rules for [Roost, Levitate and Air Balloon](2026-12-25-roost-levitate-balloon.md)
  (170 to 148 against the version without them), and [no longer expecting old choices again](2026-12-25-old-choices.md). The second one can't show here,
  because the bots had no memory of each other. Against an opponent it had met 12 times, the bot won 186 of 300 with it and 144 of 300 without it.
