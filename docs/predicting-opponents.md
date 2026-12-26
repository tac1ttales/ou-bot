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
always run from others. It learned from 75 million choices in almost all public Gen 9 OU battles
since December 2023, about 2.5 million.

**2. What does this player do differently?** A second network (`HabitModel`) compares every choice with what was
expected. It is a **recurrent** network, which means that it has a memory: 48 numbers that it carries from turn to turn.
After each turn it decides what to keep and what to overwrite. It also uses the sum of all differences from
earlier battles against the same player, which the bot saves in `games.jsonl`.

**Players we meet often** get their own copy of the first network (`Regulars`). Once we have played someone ten times, the copy learns
from our battles against them, one after the other, and then predicts the next one together with the original (30% original, 70% copy).
This mostly helps against bots, which play the same way every time but not the way people do. It happens in the background: when the bot starts, it goes
through your saved battles (about half a minute for 432 battles), and after each battle it learns from that one. `--regulars no` turns it off.

**3. How careful are they?** People make mistakes, but if the bot waits for a mistake that a careful player never makes, it
plays badly itself. So `Expectation` keeps five explanations, from half as careful as is usual at this rating to
eight times as careful, and checks after every turn which one fits best.

**4. Using it.** With `--reply 90`, in 90% of its tries, the search lets the opponent's choice *this turn* follow the
prediction. For later turns it still expects good play. The default is 0, which
means off, because matches against bots showed no gain, and only games against people can settle it. Without the switch, the bot still notes how each player differs from others.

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

## Do more battles help?

Yes. This exam is always the same: 3,000 battles from December 10 to 25, 2026, newer than everything the networks learned from.

| Learned from | Likeliest choice right | Surprise |
| --- | --- | --- |
| 20,000 battles of 2024 | 50.9% | 1.365 |
| 20,000 battles of 2025 | 51.1% | 1.356 |
| 20,000 battles since September 2026 | 52.0% | 1.335 |
| 97,000 battles since September 2026 | 52.8% | 1.310 |
| 449,000 battles, old and new | 53.2% | 1.299 |
| the same 449,000, with a network three times as wide | 54.2% | 1.265 |
| all 2.48 million, also the wide one | 55.0% | 1.244 |

Two things stand out. Recent battles teach more than old ones, because the popular teams change, so the network sees the newest battles
last. And a bigger network only pays off with more battles to learn from. (This table was measured with slightly older code. With the
present code, which reads some positions better, the last row is 55.5% and 1.230.)

The battles came from a [public collection](https://huggingface.co/datasets/HolidayOugi/pokemon-showdown-replays), and the weeks
missing there from Showdown itself. The page states no license and the battles contain usernames, so we learn from them but don't pass them on.

**This repository doesn't contain the two networks**, `reply_model.txt` and `habit_model.txt` in `data/human/gen9ou/`, for the same reason. The bot
plays without them, and `--reply` then predicts nothing. To make your own, download replays with `scripts/update_replays.js` and run `oubot learn`
([human-replays.md](human-replays.md)).

## Is the prediction better?

The numbers in this section were measured with the first, smaller network.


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

**Against a simulated person.** Here the opponent mixes our search with what people usually do, about as well as someone rated 1800.
The bot starts with one Pokémon less, because otherwise it wins nearly everything. Both sides think equally long.

| Search steps per choice | Without the prediction | With it |
| --- | --- | --- |
| 1,500 (2,000 games each) | 55.6% | 53.0% |
| 6,000 (3,000 games each) | 60.8% | 63.8% |
| 24,000 (1,000 games each, with the final network) | 66.2% | 70.5% |

So the prediction needs thinking time to pay off, and then gains 3 to 4 points (the last two rows together: 3.3, ±2.1). Take this with a grain of salt: the simulated
person comes from a network much like the one that predicts it, and real people are less obliging. (The first two rows used the network from 449,000 battles.)

### What went wrong on the way

- The first version trusted the prediction fully and lost 273 to 326 against the bot without it. It was waiting for human mistakes that
  the bot doesn't make. Estimating how careful the opponent is (part 3) fixed that.
- Before that, we tried asking "does this opponent play like a person or like our search?" The bot itself was taken for a person
  with 96% certainty, so that question was useless.
- A stand-in for a person, made from the network itself, was too weak to measure anything: 617 of 700 won with the first version, 611 of 700 without.

## Does it read each kind of opponent well?

Measured on 432 of the bot's ladder games up to December 26, 2026. Every battle was predicted before learning from it. As in a real battle, the bot
had to guess hidden sets.

| Opponent | Choices | Right without their own network | With it | Surprise without | With it |
| --- | --- | --- | --- | --- | --- |
| A bot we met 174 times | 3,635 | 53.0% | 55.3% | 1.489 | 1.385 |
| Other registered bots | 1,739 | 50.5% | 50.9% | 1.521 | 1.521 |
| Everybody else | 3,408 | 46.2% | 46.2% | 1.758 | 1.757 |

So it takes many battles. We met everybody else at most 30 times, and for most of them the network never came into play. Learning from the
third battle on predicted them slightly better (1.513 instead of 1.521 for the other bots), but the choices didn't improve, so the bot waits for ten.

People rated under 1300 are the hardest to predict (43%). From 1600 up it is 48%.
Later turns are easier than early ones: 45% in the first five choices, 55% after twenty, because the bot has seen more of their team.

**When it is sure, is it right?** Yes, nearly as often as it says, and only a little too sure at the top:

| It gave its first guess | It came true |
| --- | --- |
| 41% | 41% |
| 59% | 58% |
| 77% | 75% |
| 91% | 85% |

**Does it act on that?** On the same battles, against players we had met before, it chose something else in about a quarter of the turns. Those choices were worth
0.17 points of win chance per turn more (±0.12), and 0.29 (±0.13) with the players' own networks (used here from the fourth battle on), measured as in the table above.
It never bets everything on one guess: the search weighs what it wins when the guess is right against what it loses when it is wrong.

**Does it win more games?** We made a stand-in for one of our regular opponents: our search, mixed with the network that studied all 174 games. The bot knew only the first
100 of them, had one Pokémon less, and both sides searched 12,000 steps per choice. 1,000 games each:

| The bot expects | Won |
| --- | --- |
| good play (no prediction) | 73.7% |
| what people usually do | 77.6% |
| what this player does | 79.5% |

Predicting helps (5.8 points between the first and last row, ±3.7). The step from the general to the personal prediction is within luck. A stand-in made from
our own network is also easier to read than the real opponent.

What we tried and dropped, because the predictions on the ladder games got no better:

- One extra network for all bots together, and one for all people we met. Bots have little in common with each other, so only the personal network helps.
- Expecting what the player did last time when the same two Pokémon met. The network does that better, because positions rarely repeat exactly.
- Teaching the big network with guessed sets, as the bot sees them, instead of the real ones.

## The real test: a trial on the ladder

Bots don't have human habits, so only games against people can tell whether the prediction wins more. For that there is a trial:

```
./build/oubot ladder --public yes --games 0 --reply-trial 50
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
the guess better. This takes a few minutes and doesn't need a graphics card.

It doesn't start from nothing. Your computer has some 20,000 battles, and the network that came with the bot has seen 2.5 million. So learning goes on
from that network, once through your battles and in small steps. This is called **fine-tuning**. Tested on the newest tenth of 23,897 battles, it raised
the network from a surprise of 1.221 to 1.211, right 56.2% of the time. Getting to know the player lowers it further, to 1.187.
New networks replace the old ones only when the first network predicts the newest battles better.

The second network must learn from *honest* predictions. If the first network has studied a battle, its guesses there look too good.
So the second network learns from what the first one said *before* it studied your battles. When there is no network to go on from, two extra
networks each learn from half of the battles, and predict the other half.

Champions has no replays here yet, so the bot plays there as before.

| File | What it does |
| --- | --- |
| `src/reply_model.cpp` | part 1: what the network sees, and its chances |
| `src/habit_model.cpp` | part 2: the memory |
| `src/regulars.cpp` | a network for each player we meet often |
| `src/expectation.cpp` | part 3, and handing the prediction to the search |
| `src/search.cpp` | `carelessChoice` draws the opponent's choice from it |
| `src/learn.cpp` | learning all of it from replays |
| `tests/test_replays.cpp` | checks the arithmetic of learning, and that the network never sees the future |
