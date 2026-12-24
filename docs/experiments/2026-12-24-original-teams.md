# 2026-12-24: Can the bot invent strong teams of its own?

## Setup

- **Question:** can a search for original teams find some that are as strong as our normal ones? Earlier, no wacky team was good enough in ten builds.
- **Original:** at most three Pokémon in common with every one of the roughly 800 tournament and sample teams we know
- **Search:** `oubot grow --invent yes`, two runs of 4 rounds (the first stopped after 3), 2 to 6 minutes per round
- **Exam:** 1,000 battles in our simulator against teams that were never used for practice
- **Server test:** the two teams that passed, against the 30 built teams from [the pool's test](2026-12-24-team-pool.md)
- **Both sides:** our search bot, 0.1 seconds per move, one thread, hidden sets
- **Seats:** half of the games from each side
- **Format:** `gen9ou`. The official team validator accepts both teams
- **Hardware:** a cloud computer with 4 processor cores

## Result

| Team | Exam | Team it was compared with | On the server |
| --- | --- | --- | --- |
| Zamazenta, Mimikyu, Zapdos, Iron Treads, Slither Wing, Suicune | 77.6% | 71.2% | 273 of 485, 56% |
| Primarina, Darkrai, Zapdos, Slither Wing, Keldeo, Mimikyu | 78.8% | 74.9% | 277 of 515, 54% |

Together they won 550 of 1,000, 55.0% (95% range: 52% to 58%). No choice was refused and no game failed.

## What it means

The bot can invent teams that are about as strong as the rest of its pool (557 of 1,000 against the same
teams). The difference with the earlier wacky teams is the search. Those were judged right after the first
draft. These went through six generations of changes first, competing only with each other.

## What it does not show

- **That they beat people.** Our bot played both sides, and it may not punish what a good player would
  see. Neither team can set entry hazards like Stealth Rock, and the second one can't remove them either.
- **That the exam is strict enough.** Close relatives of the second team took it three times before one passed, which
  gives luck more chances. That is why the server test matters.
- **Which of the two is better.** The numbers per team are only known to within about 4 points.
