# Learning from battles between people

People save thousands of Showdown battles as public replays. The bot learns two things from them:
what people do in a position, and which mistakes they make at each rating (Elo).

## Once a week

```
cd ~/ou-bot
bash scripts/weekly.sh
```

It fetches the battles that are new since last time, learns from everything you have, and measures
mistakes again. The first run takes longest, up to an hour, because it downloads slowly on purpose:
the website belongs to somebody else. You can stop it with `Ctrl+C` and start it again. What was
downloaded is kept.

New numbers don't replace old ones just because they are new:

| What is learned | When it replaces the old one |
| --- | --- |
| What people do (`human_model.txt`) | when it predicts the newest battles better. It never learned from those |
| How much each fact about a position is worth (`idea.txt`) | when it passes the quiz and the exam of [`oubot train`](training.md), which tests it the next time you run it |

It also counts the [playstyles](meta-teams.md#playstyles) in those battles, gets new usage statistics and
tournament teams, and looks for better teams: see [Staying up to date](meta-teams.md#staying-up-to-date).

## Step 1: download

`scripts/update_replays.js` asks Showdown's website for the list of replays and saves each battle's
log in `build/replays/gen9ou/`, one file per month. Every rating is useful: strong players show good
moves, weaker ones show mistakes. To download more than the weekly script does:

```
node scripts/update_replays.js gen9ou 60 1000 9000      # 60 days, rated 1000 and up, at most 9000 battles
```

### Watching games that nobody uploads

Most battles are never saved as a replay. With `--watch`, the bot sits in the audience of a few others
while it plays, and saves them in the same folder:

```
./build/oubot ladder --public yes --name YOUR_BOT_NAME --watch 5
```

- It asks the server once a minute for the public battles where both players are rated 1700 or more
  (`--watch-rating`), and joins at most one every 10 seconds. It never chats.
- It uses the bot's own connection, because an account can only be logged in once. Your games come
  first: watching only means keeping the text that arrives, so it takes no thinking time.
- It skips private battles and battles of the person it is playing. When you stop the bot, the ones it is still watching are not saved.
- Names stay in the file, because a replay has them too. Keep these files to yourself, like the rest of
  `build/replays`. Chat is not saved.
- Off by default. Showdown's staff has to be fine with it, so ask them first.

The program is `src/watcher.cpp`. `tests/test_watcher.cpp` shows what it does without a server.

## Step 2: rebuild every position

A replay shows only what a spectator saw. If Gholdengo uses Trick in turn 20, a spectator doesn't
know in turn 1 that it has Trick, but we do, because we have the whole battle. So
`src/replay_reader.cpp` reads each log twice: first to collect everything that was ever revealed,
then to build the position at the start of every turn with those facts. What was never shown, such
as EVs, is guessed the same way as in a real battle.

As a check, our own rules must allow what people did. Out of about 1.14 million choices they called
1,127 impossible, about 1 in 1,000.

## Step 3: learn what people do

`src/human_model.cpp` describes each possible choice with about 50 numbers: how much damage it does,
if it knocks out, if the Pokémon that comes in is safe, and so on. Every number gets a weight. The
weights are set so that the choices people really made get a high chance. You can read them in
`human_model.txt`. For example, `teraKnocksOut` is positive: people like to Terastallize when that
turns a hit into a knockout.

Every common move also has its own weight, because people like some moves more than their damage
explains.

Terastallizing has more numbers of its own (`terafact` and `terauser` in the file). [tera.md](tera.md) explains them.

Each weight has a second part for the player's rating, so the model can answer "what would someone
rated 1200 do?"

The current numbers come from 982,437 choices in 22,666 battles. On newer battles that it had not
learned from, its first guess was right 41% of the time, with about 9 choices to pick from.

**Mixing it with our search predicts people better.** People do what is usual, but they also see when
something else is clearly good. `personChances` in `src/human_model.cpp` combines both. On 4,716 choices:

| Prediction | First guess right |
| --- | --- |
| Our search alone | 39% |
| What people usually do | 42% |
| Both together | 45% |

A newer and better prediction of the opponent's next choice is explained in [predicting-opponents.md](predicting-opponents.md).

## What we use it for

**The search.** With `--guide 30`, the bot starts its thinking with what a strong player would
probably do, and spends less time on moves that nobody would make. See the results below.

**Opponents.** The mixed prediction and the table of mistakes help to judge how well an opponent plays; see [skill.md](skill.md).

## Mistakes by rating

`oubot mistakes` takes choices from the replays and lets our search think about each position,
knowing only what the player could know. The cost of a choice is the win chance of the best option
minus the win chance of what they did. A cost of 10% or more is called a mistake, 20% a blunder.

From 16,025 choices:

| Rating | Average cost | Mistakes per 100 choices | Blunders per 100 choices |
| --- | --- | --- | --- |
| 1000 | 3.4% | 10.1 | 2.5 |
| 1100 | 3.4% | 9.3 | 2.6 |
| 1200 | 3.1% | 7.6 | 2.5 |
| 1300 | 3.1% | 8.1 | 1.9 |
| 1400 | 3.0% | 8.0 | 2.3 |
| 1500 | 2.7% | 7.6 | 1.9 |
| 1600 | 2.3% | 5.9 | 1.3 |
| 1700 | 2.4% | 6.3 | 1.5 |
| 1800 | 2.3% | 4.7 | 1.3 |
| 1900 and tournaments | 2.5% | 6.3 | 0.7 |

- **What weaker players do more often:** pick the wrong attack (2.4 times per 100 choices at 1000,
  0.9 at 1700), and set up or heal while in danger (1.2 against 0.2).
- **What everybody does:** switch into a strong hit, about 1 in 100 choices at almost every rating.
- **One battle says little.** Good players have bad turns too. It takes about 35 choices, one or two
  battles, before the difference between 1000 and 1600 is as large as the usual luck.
- **This is our bot's opinion.** Strong players sometimes see things that it doesn't. When it judges
  the same position twice, it disagrees with itself by 0.7% on average.
- People choose which battles to save, so these may not be typical ones.

## Does it make the bot stronger?

Yes, a little, as a guide for the search. In five matches with 1,900 battles in total, the bot with the
guide won about 54% against the same bot without it. One more match, which also changed another setting,
ended even: 201 won, 198 lost.
Learning from people what a position is worth did not help, so those numbers still come from self-play.
All results, including the ones that failed, are in
[the experiment](experiments/2026-12-24-human-replays.md).
