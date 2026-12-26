# Let the bot run itself

`oubot run` is one command that does everything: it plays rated games, accepts challenges, studies, tests what it
learned, keeps only what wins more, and writes you a report. You start it and leave it alone.

## Start it

```
cd ~/ou-bot
./build/oubot run --public yes --name YOUR_BOT_NAME --parallel 2
```

It asks for the password, as `ladder` does. Every option of [`ladder`](ladder.md) works here too, such as `--parallel`
or `--ms`. For studying it needs `node`, `git` and `curl` (`sudo apt install nodejs npm git curl`) and an internet connection.

Keep the laptop plugged in, on a hard surface, and don't let it sleep. Leave the window open.

## Look at what it does

Open a second Ubuntu window:

```
cd ~/ou-bot
./build/oubot report
```

This shows how the games went, which teams do badly, possible mistakes, and what was changed. The bot also saves it as
`report.txt` in its folder, and one for each day in `run/gen9ou/reports`.

The games themselves are printed in `run/gen9ou/online.txt`. To follow them live: `tail -F run/gen9ou/online.txt`
(`tail` shows the end of a file, `-F` keeps showing new lines; Ctrl+C ends `tail`, not the bot).

## Stop it

Press **Ctrl+C once** in its window. It finishes the running games, saves everything and ends. Press it again to stop at
once, which can lose the running games. The same command goes on where it stopped, also after a crash or a restart
of the computer.

If the latest change was a mistake, stop the bot and take it back:

```
./build/oubot undo
```

It can take back the last three changes, one after the other.

## What a day looks like

| Hours | What it does |
| --- | --- |
| 9 | plays rated games, and keeps one place free for challengers |
| up to 3 | studies, and still plays anybody who challenges it |
| 9 | plays |
| up to 3 | studies |

If there is nothing to study, it plays on. `--study-hours 4` changes the 6 hours per day; `--study-hours 0.1` nearly
turns studying off. The split is a guess, not something we measured.

Rated games and studying never happen at the same time, because both need the processor. An account can also be logged in only
once, so the program always ends one way of playing before it starts the other.

## What it studies

The first one in this list that is due:

| Job | When | What it is |
| --- | --- | --- |
| `refresh` | every 7 days | new battles, usage, teams and bans ([meta-teams.md](meta-teams.md)) |
| `own` | after a new download | which is better: what it had learned itself, or what came with the download |
| `fix` | when a team keeps losing | looks for a better set or Pokémon for it (see below) |
| `masters` | after new teams came in | practices the master teams again ([masters.md](masters.md)) |
| `learn` | every 7 days | what people do, from their battles ([human-replays.md](human-replays.md)) |
| `grow` | every 7 days | new teams of its own ([meta-teams.md](meta-teams.md)) |
| `strongest` | every 7 days | searches for a team that beats the ladder's teams more often than the master teams do (see below) |
| `train` | every 3 days | one round of training against itself ([training.md](training.md)) |

A job that isn't finished when the study time is over goes on the next time. After ten study times without an end, it makes room for the others for a week. One that fails is tried again the next day.
`--jobs refresh,fix` allows only those two.

## How a change gets in

1. **A copy.** Every job works in a copy of the bot's files, `run/gen9ou/workshop`. The bot plays on with the real ones.
2. **An exam.** The bot with the copy plays the current bot on a private Showdown server on your computer, with hidden teams and
   from both seats. For changes in how it plays, both sides use the same teams.
3. **In or out.** A new idea needs a clear lead: more than 2 standard errors after 600 games, which is about 324 wins.
   Newer data gets in unless it loses clearly, because old data gets worse with time. Banned teams leave without an exam.
4. **The ladder checks it.** After 100, 200 and 300 rated games: did the bot do clearly worse than its rating from before
   the change? Then the change goes back. This only notices big mistakes, about 13 points of win rate or more, because luck is large.

What is a *standard error*? How far a result usually moves by luck alone. With 600 games it is about 2 points. So 52% can
easily be luck, and 54% hardly.

What that means, calculated with 2,000 invented exams each: about 2 of 100 useless changes get in anyway. A change that wins 55% gets in 64 times
out of 100, and one that wins 60% nearly always. Small real gains are often missed.

## When a team keeps losing

The bot compares each team with what the ratings predict, and with its other teams. No single opponent counts for more
than 15% of the games. A team is called losing after at least 40 games, and only if bad luck explains it less than once in 100.

All six sets of a team win and lose together, so the ladder can't say which one is at fault. It only gives an order: the
Pokémon whose games went worst comes first. Then the job `fix` looks for a better set or another Pokémon for that place, and the
changed team has to win two exams against the old one.

## Looking for a stronger team

The job `strongest` runs `scripts/find_strongest.sh`. That script invents new teams, and lets the best one and the master teams play on the
private server against teams from the ladder and from tournaments that nobody practiced against. The new team has to win clearly more often.

If it does, three things follow:

1. It is saved in `teams/strongest/gen9ou`, and the next search starts from there too.
2. It practices, and takes the test for a place among the [master teams](masters.md).
3. If it gets a place, the bot with it plays an exam against the bot without it. It stays unless it clearly loses. One new team among several changes
   the bot's results too little for a clear lead, and it has already shown twice that it is good.

Expect "No team was clearly stronger" in most weeks.

## The trial of the prediction

The bot can predict its opponent's next choice with machine learning ([predicting-opponents.md](predicting-opponents.md)). Nobody
knows yet whether that wins more games. So it is used in a random half of the rated games. After 400 of them the bot decides by itself: on if it clearly
helped, off if not.

## What it can't do

- **Have new ideas.** It can find out that something keeps failing, but not write code for an idea it doesn't have.
- **Install a new version.** You do that as always. What it learned is not lost: it plays an exam against what came with the download.
- **Get better every day.** Most study jobs will end with "nothing better". That is what careful testing looks like.

## The files

Everything is in `run/gen9ou`, which Git ignores.

| File | Contents |
| --- | --- |
| `journal.txt` | what it did, one line each |
| `state.txt` | what it has to remember: the running block, when each job was done |
| `versions/` | the last three changes with the files they replaced, and a second copy of everything it learned |
| `workshop/` | the copy that the running job works in |
| `online.txt`, `study.txt`, `server.txt` | what the game program, the study job and the test server print |

## How the code works

- `src/manager.cpp`: the loop, the jobs and the report. `rest()` is called whenever something waits. It keeps the games going and
  notices Ctrl+C.
- `src/process.cpp`: starts other programs. On Linux a program is started by splitting in two (`fork`), and one half then turns into the
  new program (`exec`). A *lock file* makes sure that two programs never use the account at the same time, even after a crash.
- `src/versions.cpp`: the copy, the exchange of files and undo. A note is written before files move, so that an exchange that was cut
  off is finished at the next start.
- `src/exam.cpp`: the exam and its rules.
- `src/ladder_stats.cpp`: which teams and choices do badly in rated games.

The password stays in the memory of these programs. The manager hands it to the game program directly, and it is never written to a file.
