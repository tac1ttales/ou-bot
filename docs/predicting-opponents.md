# Predicting what the opponent will do

After running the bot on the ladder, the project owner noticed that it wasn't good at predicting switches, and asked
for machine learning that predicts what opponents do. This page explains what was wrong, how the prediction
works, and how we know it helps.

## What was wrong

The bot searches by playing both sides. The opponent inside its head was a copy of itself: it picked what
the search thinks is best, and was very sure about it. People have habits, they see different things,
and they often stay in when the bot would leave.

We took 115 ladder games and looked at 2,017 turns through the bot's eyes. How likely did it think a switch
was, and how often did the opponent really switch?

| The bot said | They switched, before | They switched, now |
| --- | --- | --- |
| 0 to 5% | 5% | 2% |
| 30 to 50% | 30% | 41% |
| 50 to 75% | 46% | 59% |
| 75 to 100% (87% on average) | 70% | 86% |

A good prediction means what it says: of all the times it says 86%, a switch should come 86% of the time.
Now it does.

## How it works

Four parts, one after the other.

**1. What do people do here?** A small neural network (`ReplyModel`) scores every choice the opponent has. It
looks at about 100 numbers: does this knock out, is the Pokémon that comes in safe, how often did
this player switch so far? It also knows who is on the field, because people know that some Pokémon
always run from others. It learned from 983,000 choices in public battles.

**2. What does this player do differently?** A second network (`HabitModel`) compares every choice with what was
expected. It is a **recurrent** network, which means that it has a memory: 48 numbers that it carries from turn to turn.
After each turn it decides what to keep and what to overwrite. It also uses the sum of all differences from
earlier battles against the same player, which the bot saves in `games.jsonl`.

**3. How careful are they?** People make mistakes, but if the bot waits for a mistake that a careful player never makes, it
plays badly itself. So `Expectation` keeps five explanations, from half as careful as is usual at this rating to
eight times as careful, and checks after every turn which one fits best.

**4. Using it.** With `--reply 90`, in 90% of its tries, the search lets the opponent's choice *this turn* follow the
prediction. For later turns it still expects good play. The default is 0, which
means off, because matches against bots showed no gain. Without the switch, the bot still notes how each player differs from others.

## Which kind of machine learning?

We compared several on the newest tenth of the replays, 155,000 choices that none of them had learned from. "Surprise" says how far off the
predictions are: 0 would be perfect, and lower is better. The rows with a memory only used the first 40 turns of each battle, so
only compare rows inside one table.

| Method, tested on all turns | Likeliest choice right | Surprise |
| --- | --- | --- |
| The simple model the bot already had (one weight per number) | 41% | not compared |
| Neural network | 52.5% | 1.31 |
| Neural network and getting to know the player | not measured here | 1.28 |

These percentages are higher than the ones further down, because here the models see everything on the field. In a real battle
the bot has to guess hidden moves and items first.

| Decision trees, tested on 40,000 of the choices | Surprise |
| --- | --- |
| 250 decision trees, learned from 220,000 choices | 1.40 |
| Neural network, learned from all lessons | 1.31 |
| Trees that correct the network | 1.30 |

| Ways to get to know a player, first 40 turns | Surprise |
| --- | --- |
| Network alone | 1.329 |
| + earlier battles of this player | 1.319 |
| + a running sum of this battle too | 1.314 |
| + a memory (recurrent network) and earlier battles | 1.304 |

The trees had fewer lessons, so that comparison isn't quite fair to them. Making the memory twice as
large didn't help.

## Is the prediction better?

"Right" means that the likeliest choice was exactly what happened, out of about nine.

| | 115 ladder games of the bot | Other people's battles |
| --- | --- | --- |
| Before (the search alone) | right 41% of the time | 38% |
| Now | 47% | 48% |
| When they switched, "switch to this one" was the top guess, before | 42% | 24% |
| The same, now | 38% | 28% |

The last two rows are mixed. The old bot said "switch" more often, so on the ladder it was right a little more often when one came,
and it was wrong more often when none came.
**Nobody can predict people perfectly**, so the bot works with chances and never bets everything on one guess.

## Does the bot play better?

| Test | Result |
| --- | --- |
| Against what people really did, 130 battles from replays | choices better by 0.45 points of win chance per turn (±0.15) |
| Against what people really did, 111 of the bot's ladder games | better by 0.35 points per turn (±0.22) |
| Same teams, against the bot without it | 448 won, 451 lost, 1 tied: even |
| Foul Play, 0.3 seconds per choice | 95 won and 44 lost with it, 96 won and 35 lost without it: no proven difference |

For the first two rows, both versions of the bot looked at the same turn. When they disagreed, we played both choices against what the
person really did, and let the search judge the two positions. That search is our own, so it shares the bot's blind spots.
The points are also not simply added up over a battle.

Being even against ourselves is what we want there: that opponent makes no typical human mistakes, so there is nothing to gain,
and the prediction must not cost anything.

Against Foul Play, another strong bot, it won 68% with the prediction and 73% without it. A gap of 5 points is well within luck here: with
this few battles it can easily be off by 11 points in either direction. So we can't say that it hurts, but it didn't help against that bot.
Foul Play is a searching bot too, so we don't expect it to have human habits.

### What went wrong on the way

- The first version trusted the prediction fully and lost 273 to 326 against the bot without it. It was waiting for human mistakes that
  the bot doesn't make. Estimating how careful the opponent is (part 3) fixed that.
- Before that, we tried asking "does this opponent play like a person or like our search?" The bot itself was taken for a person
  with 96% certainty, so that question was useless.
- A stand-in for a person, made from the network itself, was too weak to measure anything: 617 of 700 won with the first version, 611 of 700 without.

## The real test: a trial on the ladder

Bots don't have human habits, so only games against people can tell whether the prediction wins more. For that there is a trial:

```
./build/oubot ladder --public yes --registered yes --games 0 --reply-trial 50
```

The bot then uses the prediction in a random half of its games, and plays the other half as before. Everything else is the same in both halves: the
hour of the day, the rating, the opponents who are online. That makes it a fair comparison. Doctors test medicine the same way.
Every line in `games.jsonl` says whether the prediction was used (`reply` is 90 or 0). This counts the two halves:

```
node scripts/reply_trial.js logs/ladder/games.jsonl
```

It needs patience. After 400 games the result is only known to within about 10 points either way, and after 1,600 games to within 5. Decide before you start how
many games you will play: whoever looks after every game and stops when it looks good will fool themselves. If the prediction is worse than the usual play,
the trial also costs some rating while it runs.

## How it learns

`oubot learn`, which `scripts/weekly.sh` runs once a week, also teaches these networks. It guesses each choice in the
replays, looks at what the person did, and moves every number in the network a tiny step in the direction that would have made
the guess better. New networks replace the old ones only when the first network predicts the newest battles better.
This part took about five minutes here and doesn't need a graphics card.

The second network must learn from *honest* predictions. If the first network has already seen a battle, its guesses there look too good.
So two extra networks each learn from half of the battles, and predict the other half.

The prediction has not learned from Champions replays yet, so there the bot plays as before.

| File | What it does |
| --- | --- |
| `src/reply_model.cpp` | part 1: what the network sees, and its chances |
| `src/habit_model.cpp` | part 2: the memory |
| `src/expectation.cpp` | part 3, and handing the prediction to the search |
| `src/search.cpp` | `carelessChoice` draws the opponent's choice from it |
| `src/learn.cpp` | learning all of it from replays |
| `tests/test_replays.cpp` | checks the arithmetic of learning, and that the network never sees the future |
