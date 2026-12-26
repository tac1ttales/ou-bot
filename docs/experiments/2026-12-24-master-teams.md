# 2026-12-24: Is a small set of tested master teams better than what the bot builds?

## Setup

- **Our bot:** the default settings. Both sides are the same bot, so only the teams (and what it learned
  about them) differ
- **Format:** gen9ou on our own Showdown server, 0.1 seconds per choice, one thread
- **Not in use:** opponent memory and known teams, so that no side recognizes the other's teams

## First set: chosen by battles against real teams

`oubot masters` tested ten candidates. Each number is a win rate in the simulator against real teams that
were not in the practice, with hidden sets, 1,000 battles.

| Team | Without practice | With practice | In new battles | |
| --- | --- | --- | --- | --- |
| moltres | 79.0% | 77.4% | 79.5% | master |
| cinderace_3 | 78.0% | 77.3% | 76.8% | master |
| great_tusk_by_moltres_scl | 74.8% | 78.2% | 76.8% | master |
| irontreads_2 | 69.6% | 72.7% | 76.2% | master |
| greattusk_3 | 75.5% | 77.3% | 75.6% | not clearly better than a master |
| ceruledge | 71.4% | 72.2% | 74.0% | replaced by moltres |
| ironvaliant | 72.6% | 72.1% | 70.3% | not clearly better |
| glimmora_2 | 69.5% | 66.8% | 68.0% | replaced by irontreads_2 |
| skarmory | 70.1% | | | too far behind |
| stall | 56.1% | | | too far behind |

Each is known to about 3 points either way. Practice clearly helped only the stall team
([mastery and lessons](2026-12-24-mastery-and-lessons.md)), which isn't strong enough even so.

**On the server** against freshly built teams (`--team build`), the first set won 414 of 600, or 69%
(65 to 73%): 206 of 300 listed first and 208 of 300 listed second.

## A better exam

Against real teams nearly all good teams win 70 to 80%. We compared two kinds of opponents with server
matches that the team pool had played (120 to 515 games per team):

| Team | Server | Against 22 strong built teams |
| --- | --- | --- |
| greattusk_3 | 64% | 72.7% |
| cinderace_3 | 64% | 62.8% |
| zamazenta | 56% | 66.1% |
| ironvaliant | 56% | 64.7% |
| idea_1 | 54% | 52.5% |
| irontreads_2 | 51% | 62.7% |
| glimmora_2 | 48% | 54.5% |

The correlation is 0.67. The pool's exam against real teams put all seven between 73% and 79%. So now half of the
exam is against strong teams. The moltres team, first above, won only 54.9% against them.

## Second set: chosen by the new exam

Fourteen candidates, 1,000 battles per exam. The two exams in the middle used the same battles, so they
can be compared directly.

| Team | Without practice | With practice | Difference | In new battles | |
| --- | --- | --- | --- | --- | --- |
| cinderace_3 | 70.9% | 73.6% | +2.7 | 73.8% | master |
| zamazenta | 68.2% | 72.1% | +3.9 | 73.1% | master |
| great_tusk_by_moltres_scl | 70.9% | 71.7% | +0.8 | 72.9% | master |
| irontreads_2 | 66.1% | 72.0% | +5.9 | 70.8% | master |
| greattusk_3 | 69.8% | 72.1% | +2.3 | 71.0% | too much like great_tusk, not clearly better |
| ceruledge | 59.3% | 68.5% | +9.2 | 66.7% | replaced by zamazenta |
| moltres | 65.2% | 67.7% | +2.5 | 65.9% | not clearly better |
| ironvaliant | 69.7% | 68.1% | -1.6 | 65.6% | not clearly better |
| walking_wake | 59.5% | 62.2% | +2.7 | 64.6% | not clearly better |
| idea_1 | 62.8% | 65.8% | +3.0 | 63.3% | not clearly better |
| ogerpon | 63.8% | 62.0% | -1.8 | 61.4% | not clearly better |
| glimmora_2 | 56.2% | 60.4% | +4.2 | 59.9% | replaced by irontreads_2 |
| skarmory | 58.1% | | | | too far behind |
| stall | 52.8% | | | | too far behind |

Practice helped ten of twelve teams, by 2.8 points on average. In the first round of candidates that wasn't
visible. Between the two, the exam got the strong rivals and the simulator got more of Showdown's rules, so we
can't say which of the two made the difference.

**On the server:**

| Match | Listed first | Listed second | Together (95% interval) |
| --- | --- | --- | --- |
| Four masters against the bot's own pool | 158 of 300 | 184 of 300 | 342 of 600, 57% (53 to 61%) |
| The same four teams on both sides, only one side with its practice | 166 of 300 | 173 of 300 | 339 of 600, 56.5% (52 to 60%) |

So practice really makes the bot play these teams better, and the masters beat the bot's other teams. Three of the
four are in the pool too, so part of the first result also comes from practice. The second match was
interrupted after 229 games by a restart of the computer and finished with other seeds.

## Third set: teams that fit together

Two of these four don't fit together: irontreads_2 brings rain that its partners hardly use, and zamazenta had
nobody to set entry hazards. They left. There were now up to six places, no Pokémon may be on more than half
of them, and new candidates came from the team pool:

| Team | Without practice | With practice | In new battles | |
| --- | --- | --- | --- | --- |
| zamazenta_2 (with Stealth Rock) | 68.1% | 75.8% | 75.4% | master |
| cinderace_3 (from the second set) | 70.9% | 73.6% | 73.8% | master |
| great_tusk_by_moltres_scl (from the second set) | 70.9% | 71.7% | 72.9% | master |
| cresselia | 68.6% | 69.3% | 70.0% | master |
| ogerponwellspring (a rain team) | 64.6% | 65.0% | 66.6% | not clearly better than the master it would replace |
| ogerpon_kyurem | 61.9% | 62.9% | 64.7% | took a free place at first |
| walking_wake | 59.6% | 61.0% | 59.8% | took a free place at first |

Then the six, and glimmora_2, which had done well for the pool, played the pool's newest teams on the server.
We stopped after 347 games, because the picture was clear. (92 games before that, 43 won, were
played without saving who used which team.)

| Team | Won | Lost | Win rate |
| --- | --- | --- | --- |
| great_tusk_by_moltres_scl | 32 | 22 | 59% |
| zamazenta_2 | 21 | 15 | 58% |
| cresselia | 30 | 24 | 56% |
| cinderace_3 | 22 | 24 | 48% |
| glimmora_2 | 21 | 29 | 42% |
| walking_wake | 21 | 33 | 39% |
| ogerpon_kyurem | 17 | 36 | 32% |

Each is only known to about 15 points. But the three teams with the lowest exam scores are also the three that
lost most here, so the exam points the right way. Since then a free place stays free
rather than going to a team more than 8 points behind the average master. That leaves four masters.

## The final four on the server

New battles with the version of December 25, all settings at their defaults, against the pool's twelve newest teams:

| Match | Listed first | Listed second | Together (95% interval) |
| --- | --- | --- | --- |
| The final four against the bot's own pool | 174 of 300 | 164 of 300 | 338 of 600, 56% (52 to 60%) |

| Master | Won | Lost | Win rate |
| --- | --- | --- | --- |
| great_tusk_by_moltres_scl | 89 | 60 | 60% |
| cinderace_3 | 89 | 62 | 59% |
| zamazenta_2 | 83 | 65 | 56% |
| cresselia | 77 | 75 | 51% |

So they beat the pool as clearly as the second set did, and now all of them fit together. Cresselia is the weakest and
the first to go when something better turns up.

## What it does not show

- How the masters do against people or other bots. Our own bot played every opponent.
- Seven teams are few for a correlation, and the server results are themselves uncertain by 5 to 9 points.

## After that: Cresselia leaves

Before the release we played the new version against the one on the ladder (5ff71f2), each with its own teams,
on the local server at 0.2 s. The Cresselia team was in all three matches and won 35 of 99 games (35%): 10 of 30, 15 of 39
and 10 of 30. The other three masters won more than half in the match where they all played.
So Cresselia moved to `data/masters/gen9ou/former`, and three masters are left. We picked it out after seeing
the results, so a fresh match has to show whether the remaining three are really stronger.

**The fresh match:** with three masters the new version won **126 and lost 74** (63%, likely range 56 to 70%) against 5ff71f2
with its own pool. It was planned for 600 games and stopped at 200. With the same teams on both sides, the new version won
168, lost 152 and tied 1, so most of the gain comes from the teams and the practice with them, not from better play in general.

## A mistake in the exam: stall needs time to think

The stall team had failed the exam: 52.8% without practice, "too far behind". But on the server, at 0.1 seconds per
choice and with its practice, it did as well as the masters or better:

| Stall team against | Listed first | Listed second | Together |
| --- | --- | --- | --- |
| The bot's own pool | 78 of 120 | 78 of 120 | 156 of 240, 65% (59 to 71%) |
| The bot's own pool, an earlier match | 40 of 60 | | |
| The 22 strong built teams | 49 of 60 | | |

The four masters had won 56% against that pool. The exam gave both sides 2,048 positions per choice, and
on the server the bot searched about 13,700. So we tried other settings in the simulator, always with practice,
200 battles against the strong built teams (each give or take 7 points):

| Positions per choice | Human guide | Stall | great_tusk_by_moltres_scl |
| --- | --- | --- | --- |
| 2,048 | off | 56.5% (59.0% with the endgame numbers) | |
| 8,192 | off | 60.0% | |
| 2,048 | on | 65.0% | 73.8% |
| 10,000 | on | 69.8% | 71.5% |

At real depth the two teams are about even. Each step here is small compared with the uncertainty, but all point
the same way. Stall plans over many turns, so a shallow search hurts it more. Since then the exam
uses 8,192 positions and the guide, and the stall team is a master. Its score in `masters.txt` (64.6%) comes
from an exam with the guide but only 2,048 positions. The next run of `oubot masters` tests all of them again.

We had looked at the stall team again only because someone asked for its logs. Other teams that failed the old exam
may have been misjudged too, slow ones most of all.

**The stall team on our server:** alone against the pool of 5ff71f2 (0.2 s per choice, both seats), it won **111 and lost 37** (75%, likely range
67 to 81%). The three other masters together won 126 of 200 against the same pool. Its games lasted 78 turns on average, and 161 at most.

## A sixth master: Regenerator

The team builder found two Regenerator teams (Slowking-Galar and Alomomola heal when they switch out) that won 177 of 275
and 173 of 300 on the server against four masters and four pool teams, without practice. They share five
Pokémon, so only one can be a master. After 6,000 practice games each, they played all five masters on our server, 0.1
seconds per choice, 200 games from each seat:

| Team | Against the three normal masters | Against the two stall masters | Together |
| --- | --- | --- | --- |
| regenerator_1 | 74 of 102, 73% (63 to 80%) | 14 of 89, 16% | 88 of 191, 46% |
| regenerator_2 | 79 of 127, 62% (54 to 70%) | 9 of 82, 11% | 88 of 209, 42% |

regenerator_1 took the last free place. It clearly beats the normal masters, but it is helpless against stall, so it is a
gamble that few opponents bring stall. Its score in `masters.txt` is the one without practice, from the first
match. We didn't test whether practice helped it.

The table also shows how strong the stall teams are here: they won 148 of 171. That is against our own bot.
Part of it may be that the bot plays badly *against* stall, so people may do better.

## Hyper offense takes the Regenerator place (26 December)

The project owner wanted more kinds of teams among the masters, hyper offense above all, also to beat stall. The team builder
found two such teams that did well in new games. After 6,000 practice games each, they and three other teams
played on our server, 0.1 seconds per choice, from both seats. The opponents were 30 strong teams that nobody had practiced
against, and 14 stall teams, a little more than half of the games.
We had planned 800 games and stopped after 648, because the difference to regenerator_1 was clear.

| Team | Practiced | Against the 30 teams | Against stall | Together |
| --- | --- | --- | --- | --- |
| great_tusk_by_moltres_scl | yes | 39 of 58, 67% | 64 of 80, 80% | 103 of 138, 75% |
| hyperoffense_moltres | yes | 40 of 61, 66% | 42 of 67, 63% | 82 of 128, 64% |
| wishregenerator_original_2 | no | 37 of 57, 65% | 37 of 65, 57% | 74 of 122, 61% |
| ho_3 (hyper offense) | yes | 31 of 51, 61% | 37 of 66, 56% | 68 of 117, 58% |
| regenerator_1 | yes | 50 of 71, 70% | 24 of 72, 33% | 74 of 143, 52% |

hyperoffense_moltres is about as good as regenerator_1 against ordinary teams and nearly twice as good against stall, which
the team builder's earlier matches showed too. It takes the place, and regenerator_1 moves to the former masters.
It shares only one Pokémon with any other master, ho_3 shares three with cinderace_3.

In a short exam in our simulator (600 battles, give or take 2 points), practice lifted hyperoffense_moltres from
61.2% to 67.5%. That exam rated zamazenta_2 with Heatran instead of Mimikyu at 75.2%, the Mimikyu version at 71.5%. We keep
Mimikyu for now, because that team has the best record on the real ladder.
