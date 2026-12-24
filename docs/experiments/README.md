# Experiments

Every strength claim in this project points to an entry here.

| Date | Question | Result |
| --- | --- | --- |
| 2026-12-24 | [Does the advisor read a battle correctly?](2026-12-24-advisor.md) | Mostly: HP within 2 points in 97% of checks. Whether its advice helps was not measured |
| 2026-12-24 | [Does remembering opponents win more games?](2026-12-24-opponent-memory.md) | Not by itself after one game. Choosing a team for the opponent looks useful: 91 of 150 |
| 2026-12-24 | [Do better guesses and a later Terastallization help?](2026-12-24-guessing-and-tera.md) | Terastallizing later probably helps a little. Still 20 to 30 against Foul Play |
| 2026-12-24 | [Does tournament data make better teams?](2026-12-24-tournament-data.md) | No measurable gain: 254 of 400 with it, 266 of 400 without |
| 2026-12-24 | [Do the teams the bot builds for itself help?](2026-12-24-built-teams.md) | Somewhat: 117 of 200 against Smogon's sample teams, which it also practises against |
| 2026-12-24 | [How does the bot do against Foul Play with its own set collection?](2026-12-24-foul-play-rematch.md) | Probably behind: 20 won, 30 lost |
| 2026-12-24 | [How does the first Gen 9 OU bot do against other bots?](2026-12-24-gen9-ou-first-batches.md) | About even with a limited Foul Play: 23 won, 27 lost. Beats simple bots |
| 2026-12-24 | [Can it play Champions OU, and beat simple bots?](2026-12-24-champions-baselines.md) | Yes: 90 of 100 against a strongest-attack bot. Weak opponents only |

To add one, copy [the template](template.md).

## Ground rules

- Write down the question and the number of battles before starting.
- Report wins, losses, ties and crashes, not only the win rate.
- Record the exact commit, teams and opponent version, so the run can be repeated.
- Give the uncertainty. With 100 battles, a 50% win rate is only known to within about 10 points either way.
- Keep results that disappoint.
