# Master teams

A few teams that ou-bot knows deeply and keeps up to date. It can't win every game with them:
critical hits, misses, hidden sets and bad matchups beat perfect play too. The goal is the highest win
rate that we can prove.

## Use them

```
./build/oubot challenge --user NAME
```

The bot plays its master teams unless you choose others with `--team`. It picks a different
master team from game to game, the better ones a little more often ([how it judges them](#which-master-plays)), and brings what it learned about that team ([mastery.md](mastery.md)). The teams are in `data/masters/gen9ou/teams`, and `masters.txt` next to that
folder lists their scores.

## Keep them up to date

```
./build/oubot masters --cores 10
```

It checks the masters, and every team in the bot's own pool ([meta-teams.md](meta-teams.md)) may try to
become one. `--from FOLDER` takes the teams of another folder instead. Stop it with Ctrl+C whenever you like: it saves after every team.

## How a team becomes a master

1. **Exam without practice.** 1,000 battles in our own simulator, with hidden sets. Half are against teams that
   people bring, half against strong teams that the bot built (`rivals`). A team that is too far behind
   goes home here. Both sides think about as long as in real games. That takes most of the time, but with less
   thinking a stall team looks much weaker than it is.
2. **Practice.** 6,000 battles against *other* real teams. The two groups never share the same six
   Pokémon, because beating opponents it already knows would prove little.
3. **Exam with practice.** The same 1,000 battles again. If practice didn't help, it isn't used.
4. **New battles.** Another 1,000 give the score that counts. The best of several tries was partly lucky, and
   only new battles show how good it really is.
5. **A place.** There are up to six. A free one stays free rather than going to a team that wins 8 points
   less than the average master: more teams make the bot harder to predict, but weak ones cost games. With all of them taken, the team has to beat the weakest master by more than
   luck explains.

The masters must also differ, so that nobody can prepare for all of them at once: two of them share at
most three Pokémon, and no Pokémon is on more than three of the six. A team much like one master can only
replace that one.

Before any of this, the six Pokémon must fit together. A team that brings rain which nobody uses is
refused, however often it wins ([meta-teams.md](meta-teams.md)).

## Which master plays

At its start the bot prints what it thinks of each master, for example:

```
zamazenta_2    77 ladder games, +12.7 wins more than its ratings predict. Judged +3 points against our average, give or take 4.
```

`src/judge.cpp` puts the evidence together, because each kind is wrong in its own way:

- **The exam** has many battles, but against our own bot. People and other bots play differently. So only a part
  of a difference in the exam counts. It counts for nothing when the masters took different exams.
- **Ladder games** are what matters, but there are few per team, so luck plays a big part. The more a team has
  played, the more its own record counts. The ratings say how many wins to expect, so beating strong opponents counts for more.

How the six fit together and what people bring these days count earlier: they decide which teams get into the exam.

A team that seems 5 points better is picked about 1.5 times as often, and never more than 2.2 times. So all of them keep
playing. That makes the bot harder to prepare for, and a team we are wrong about can still show it.

## When they change

| What happened | What it does |
| --- | --- |
| A stronger team turned up | It takes the place of the weakest master, or of the one it resembles |
| People bring other teams (`scripts/weekly.sh` fetched new ones) | Every master practices and is tested again. The old practice stays if it is still better |
| It clearly loses more real games than expected (at least 20 games) | It has to defend its place: teams that failed before may try again |
| You changed one of the six Pokémon by hand | It practices again |
| You only changed a set by hand | It doesn't notice. Use `--retest yes` |

Former masters move to `data/masters/gen9ou/former`.

## Why strong rivals

Against the teams that people bring, all good teams win about equally often, 73% to 79%. That doesn't
show which one is best. We compared two exams with real server matches of seven teams. Against 22 strong
built teams the same seven spread from 53% to 73%, in much the same order as on the server
(correlation 0.67). Seven teams are few, so this is a good sign and not a proof.

## What the score doesn't say

The opponents bring real teams, but our own bot plays them. Against people or other bots the numbers
will be different.
