# 2026-12-26: Can the bot build stronger teams when it knows what the ladder plays?

## Setup

- **Our bot:** version 2026-12-26.1 with the changes of this page, default settings, hidden sets, no practice files for any team
- **Opponents:** the same bot, with teams from the ladder and from tournaments
- **Format:** Gen 9 OU on a local Showdown server, half of the games from each seat
- **Time per move:** 0.1 seconds, 4 battles at once on 4 cores
- **Command to repeat it:** `bash scripts/find_strongest.sh`

## 1. Our own teams, and teams that beat us

First we let 15 of our own teams play against 319 teams that are played now. Then we did the same with 14 teams that had beaten
our bot on the ladder.

| Teams | Won | Win rate |
| --- | --- | --- |
| our own 15 | 782.5 of 1,200 | 65% |
| 14 that beat us | 298 of 600 | 50% |

So copying a team that beats us doesn't help. Its win was often the work of the player, and our bot plays it differently. The best
of our own teams were an original one around Wish and Regenerator (54 of 69) and a stall team (65.5 of 84).

## 2. Can our own simulator tell good teams from bad ones?

We compared 62 teams: how often they won in our simulator, and how often on the server. A correlation of 1 would mean the same
order, 0 no connection. After correcting for luck:

| In the simulator | Correlation with the server |
| --- | --- |
| 256 steps per choice | 0.69 |
| 1,024 steps | 0.66 |
| 1,024 steps with the guide learned from people | 0.90 |

So the search practices quickly, and the exam at its end is the slow kind.

## 3. The new teams

The first search tried new teams for eight generations. In the exam, its best team won 78.4% of 600 battles, and the best
of our known teams 73.3%. On the server:

| Team | first match | new games |
| --- | --- | --- |
| strong_1: Iron Treads, Tyranitar, Moltres, Primarina, Zapdos, Dragapult | 106 of 137, 77% | 89 of 151, 59% |
| strong_2: Great Tusk, Tyranitar, Moltres, Heatran, Zapdos, Dragapult | 105 of 151, 70% | 97 of 135, 72% |
| our original team around Wish and Regenerator | 54 of 69, 78% | 123 of 166, 74% |
| the six master teams together | | 684 of 988, 69% |

The opponents in the new games were 92 teams that nobody had practiced against.

**The best team of the first match was mostly lucky.** That is why only new games count. The other two held up. But their lead
on the masters is within luck: 5 points for the original team, give or take 7.

## 4. Hyper offense, and playing against stall

The master teams should cover more types of teams, and something should beat stall. So 12 teams played against 16 stall teams.

| Team | Type | Against stall | Against the ladder's teams |
| --- | --- | --- | --- |
| great_tusk_by_moltres_scl (master) | bulky offense | 43 of 52, 83% | 112 of 165, 68% |
| our original team around Wish and Regenerator | balance | 25 of 36, 69% | 123 of 166, 74% |
| hyperoffense_2 | hyper offense | 24 of 37, 65% | 52 of 78, 67% |
| setup_1 | hyper offense | 24 of 37, 65% | not measured |
| strong_1 | balance | 29 of 50, 58% | 89 of 151, 59% |
| glimmora_2 | bulky offense | 25 of 52, 48% | 48 of 80, 60% |
| screens_1 | bulky offense | 12 of 29, 41% | not measured |
| regenerator_1 (master) | bulky offense | 22 of 60, 37% | 110 of 159, 69% |
| ironvaliant | bulky offense | 12 of 46, 26% | 59 of 83, 71% |
| cinderace_3 (master) | bulky offense | 9 of 35, 26% | 125 of 171, 73% |
| hyperoffense_1 | hyper offense | 9 of 42, 21% | not measured |
| zamazenta_2 (master) | hyper offense | 5 of 51, 10% | 98 of 159, 62% |

Attacking a lot is not enough to beat stall: the hyper offense teams are in the upper and the lower half.

Then a search looked for hyper offense only, with 30% stall teams among its opponents and without Zamazenta. `grow --fix` looked for a
repair of zamazenta_2. We picked the best ones in one match and played them again. These are the new games:

| Team | Against 16 stall teams | Against 92 ladder and tournament teams |
| --- | --- | --- |
| ho_3: Iron Treads, Walking Wake, Primarina, Zapdos, Cinderace, Kyurem | 68 of 102, 67% | 48 of 75, 64% |
| ho_4: Moltres, Dragapult, Zapdos, Kingambit, Great Tusk, Heatran | 65 of 100, 65% | 63 of 106, 59% |
| our original team around Wish and Regenerator | 63.5 of 99, 64% | 87 of 124, 70% |
| great_tusk_by_moltres_scl (master) | 72 of 107, 67% | 74 of 108, 69% |
| zamazenta_2 (master) | 15 of 102, 15% | 64 of 104, 62% |
| zamazenta_2 with Heatran instead of Mimikyu | 34 of 96, 35% | 59 of 104, 57% |
| regenerator_1 (master) | 47 of 114, 41% | 54 of 99, 55% |

So the search does find hyper offense teams that beat stall. They are not better than the best master, only different. Heatran clearly helps
against stall. The simulator had also praised Ice Beam instead of Sleep Talk on Suicune. On the server that team won 8 of 83 against stall.

## 5. A strong opponent's Garganacl team

One regular opponent on the ladder beats us with a team around Garganacl. We rebuilt it from our logs, in two versions, with some
sets guessed. Our bot played both sides, 520 games:

| Team | Against the Garganacl team | Against stall | Against the ladder's teams |
| --- | --- | --- | --- |
| greattusk_3, an older team from our pool | 48 of 77, 62% | 54 of 95, 57% | 60 of 92, 65% |
| teams/stall/garg_sand | 43 of 74, 58% | 36.5 of 103, 35% | 51 of 83, 61% |
| ho_3 | 44 of 88, 50% | 67% | 64% |
| great_tusk_by_moltres_scl (master) | 29 of 59, 49% | 67% | 69% |
| zamazenta_2 with Heatran instead of Mimikyu | 33 of 68, 49% | 35% | 57% |
| ho_4 | 33 of 69, 48% | 65% | 59% |
| zamazenta_2 (master) | 33 of 85, 39% | 15% | 62% |
| the Garganacl team itself, in our bot's hands | | 61 of 112, 54% | 57 of 101, 56% |

greattusk_3 is the only team here without a weak side. The Garganacl team is nothing special in our bot's hands, so its player makes the difference.

## What it does not show

- Our bot played both sides. It plays stall well, and people play differently. On the ladder, only about 3% of the opponents played stall,
  and the bot won 7 of those 8 games.
- zamazenta_2 is among the weakest here, but won 66 of 77 games on the ladder, the best record of all our teams.
- No team was proven better than the master teams.
