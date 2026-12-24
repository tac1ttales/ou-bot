# Training: letting the bot play nonstop

`oubot train` lets ou-bot play battle after battle, learn from them, and keep only the
changes that make it win more. You can leave it running, stop it whenever you like, and start it
again later.

## Start it

You need two Ubuntu windows. A third is only for playing against another bot.

**Window 1: the local Showdown server** ([setup](local-server.md)). Leave it open.

```
cd ~/showdown/node_modules/pokemon-showdown
node pokemon-showdown start --no-security 8000
```

**Window 2: the training.** Go to the bot's folder first.

```
cd ~/ou-bot
./build/oubot train
```

To stop, press `Ctrl+C` **once** in window 2 and wait until the running battles are over, a minute or
two at most. Pressing it twice stops at once. Either way nothing important is lost: an exam
continues where it was the next time you start.

You don't have to do anything with the result. `accept`, `challenge`, `arena` and `ladder` use the
best version found so far, starting from the next time you run them.

## What it is learning

When the bot looks ahead, it needs to judge the positions it reaches: who is winning here? It does
this with points. A healthy Pokémon is worth 100, being burned costs some, Stealth Rock costs some
for everyone who still has to come in, and so on. Each of these numbers is a **weight**. There are
about 50, listed in `include/evaluation.h`.

A person guessed the first weights. Training replaces the guesses with numbers that fit what
happened in real battles. If the side with Stealth Rock up keeps winning more often than the
points say, Stealth Rock gets more points.

This is a small, readable version of what a neural network does. You can open
`training/gen9ou/best.txt` and see what the bot believes.

## One round

| Step | What happens | Where |
| --- | --- | --- |
| 1. Practice | The bot plays itself thousands of times with real tournament teams, and notes every position and who won | our own simulator, many battles per second |
| 2. Learn | It looks for weights that would have predicted those winners better (`learn` in `src/trainer.cpp`) | no battles |
| 3. Quiz | New weights against old ones, 2,000 battles with the same teams for both. Most ideas fail here | our own simulator |
| 4. Exam | New against old in full battles: hidden teams, real rules, normal thinking time | the Showdown server |

Only an idea that clearly wins the exam becomes the new best version. Then the next round starts
from there.

**The hunter.** Every third round belongs to a rival with one goal: beat the best version. It starts as
a copy, tries many small changes, and moves towards those that beat us most. If it finds a way, two
things happen. It takes the exam itself, because something that beats the best version may simply be
better. And it becomes a sparring partner: a third of the practice battles are against the last four
hunters, so the bot learns to deal with their tricks.

**Why the exam?** The practice battles are fast because our simulator is simplified and both sides
see everything. A change can win there and still be useless in a real battle.

**Expect most ideas to fail.** That is normal and gets more common as the bot improves. An exam takes
a few hundred battles, because a small difference looks just like luck in a short match. About 1 in
20 useless ideas passes anyway. The match against another bot shows whether the changes add up.

## Play other bots at the same time

Set up [Foul Play](foul-play.md) once. Then start it in window 3 and leave it running:

```
cd ~/foul-play
.venv/bin/python run.py --websocket-uri local --ps-username FoulPlay-1 --bot-mode accept_challenge --pokemon-format gen9ou --team-name gen9/sample --search-time-ms 300 --run-count 100000 --log-level INFO
```

And tell the training about it:

```
./build/oubot train --rival FoulPlay-1
```

The best version now plays Foul Play the whole time, next to the rounds above, and the running score
appears after each battle. Those positions are used for learning too. If Foul Play stops, training
goes on without it and tries again every 30 seconds.

`--rival` works with any bot that accepts Gen 9 OU challenges on your local server.

## Heat, battery and sleep

Training uses the processor for as long as it runs, so the laptop gets warm and its fan gets loud.

- `--cores 4` uses fewer processor threads. It learns more slowly and stays cooler. The default is
  five eighths of what you have: 10 of 16, which is 5 exam battles at a time.
- Keep it plugged in, on a hard surface.
- Windows stops everything when the laptop sleeps. To train overnight, set *Settings > System >
  Power* so that it doesn't sleep while plugged in, and leave the lid open.

## The files

Everything is in `training/gen9ou/`, which Git ignores.

| File | Contents |
| --- | --- |
| `best.txt` | the best weights so far. Delete it to start again from the ones that came with the code |
| `history.csv` | one line per round: the idea, its quiz, its exam, the verdict, and how many games all the learning had used by then |
| `games-learned-from.txt` | that number of games, kept over every start. Quiz battles are not in it, because nothing is learned from them |
| `hunter-1.txt` to `hunter-4.txt` | the rivals that found a way to beat the bot, used for practice |
| `idea.txt` | put a weights file here under this name, and it takes the quiz and the exam before the next round. Afterwards it is called `idea-tested.txt` |
| `candidate.txt`, `exam-score.txt` | only there while an exam is going on |
| `shipped.txt` | the last weights from the code that were tested, so that a new download is noticed |

Battles against the rival are saved in `logs/training`, in the [same form](ladder.md#the-data-it-saves) as
ladder games. Practice, quiz and exam battles are not saved, because they would fill the disk.

When you download a new version of the bot, unzip it over the old folder as usual. Your training stays,
and the new weights are used until you run `oubot train` again. That starts with an exam between them and
yours, and the winner stays.

## Options

| Option | Meaning | Normally |
| --- | --- | --- |
| `--cores N` | processor threads to use | 5/8 of all |
| `--rival NAME` | also keep playing this bot | nobody |
| `--weights FILE` | where to start, only while `training/gen9ou/best.txt` does not exist | the ones that came with the code |
| `--rounds N` | stop after this many rounds | 0, which means never |
| `--practice N` | practice battles per round | 4000 |
| `--exam N` | most battles in one exam | 1000 |
| `--ms N` | thinking time per choice on the server, in milliseconds | 300 |

To compare two sets of weights yourself:

```
./build/oubot arena --vs search --weights learned --vs-weights hand --team teams/smogon --vs-team teams/smogon --games 200 --parallel 5 --threads 1 --ms 300
```

`learned` is your best version, `hand` the numbers a person picked, and a file name works too.
