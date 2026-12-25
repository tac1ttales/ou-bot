# How the bot judges its opponent

Against a strong player, ou-bot should expect the best reply. Against a careless one it can
expect mistakes. So it watches how you choose, and keeps a profile of you.

## Measuring a choice

While the bot thinks about its own move, it also works out how good each of *your* options is.
Once it sees what you did, it asks three questions, in this order:

1. **Was it safe?** It was good against most of the bot's likely replies.
2. **Was it bold?** It was the best against one likely reply, and worse against the others. That is a
   prediction and not a mistake.
3. **Was it a mistake?** Something else was better whatever the bot did.

The bot only knows part of your team, so it asks these questions for several versions of it. A
version in which your choice makes sense counts more than one in which it doesn't. That way a
surprise set isn't taken for a mistake.

## From choices to a profile

| What | Meaning |
| --- | --- |
| **temperature** | how careful you are. At 0.02 you nearly always take the best option, at 0.08 you often settle for a few percent less, at 0.30 you hardly care |
| **bold share** | how often you make a prediction |
| **leanings** | whether you switch, attack, use status moves or terastallize more often than others would with the same options |

The battle log shows it:

```
## opponent so far: temperature 0.04, gives away 2.1% per choice, makes a bold prediction in 6% of choices (10 choices seen, trust 40%); switches 0.5 times as often as expected
```

That is a player who stays in too long.

**Rating or choices?** Both. The ladder rating sets the starting point, because it sums up many
games. Your choices then move the estimate away from it.

## The next game

The profile belongs to the player and not to the team. If you come back with six different
Pokémon, the bot can't reuse what it knew about your sets, but it still knows how carefully you
play, how often you predict and what you lean toward. It uses your last five games, by account
name, and they count half, because people learn and have bad days.
[memory.md](memory.md) covers what it remembers about teams.

## What human replays say

We ran the same measurement on 14,014 choices from replays of ranked battles:

| Rating | Temperature | Win chance given away per choice |
| --- | --- | --- |
| below 1200 | 0.04 | 3.4% |
| 1200 to 1399 | about 0.03 | 3.2% |
| 1400 to 1599 | 0.02 | 3.0% |
| 1600 and higher | 0.02 | 2.5% |

So stronger players do choose more carefully. These are the starting points for each rating.

Bold predictions explain about 3 to 10 of 100 choices. They are most common when a player's
Pokémon could be knocked out this turn: about 15 of 100, against 2 on a safe turn. The top players
(1900 and higher) came out at 11 of 100, but with only 384 choices that could also be 4 or 18. So
these numbers can't show yet that strong players predict more often.

## Using it

**Since December 24 the bot predicts opponents in a better way, which is still being tested and off by default: see [predicting-opponents.md](predicting-opponents.md).
With `--reply 90` it takes the place of `--careless`.**

Hoping for a mistake that never comes is dangerous. So everything here is a separate switch:

| Switch | What it does |
| --- | --- |
| `--careless 50` | in up to half of its search, you choose like a player with your profile. The share grows with what the bot has seen, and is 0 for a careful player |
| `--people no` | leaves out of that what people usually do (see [human-replays.md](human-replays.md)) |
| `--bold 100` | you make bold predictions as often as you did so far, more when your Pokémon is in danger |
| `--clues 100` | your choices change what the bot thinks you are hiding |

All are **off** unless you switch them on. The bot always writes the profile to the log and to
`games.jsonl`, so every game you play makes the next test better.

## Does it work?

**Telling players apart works.** Copies of the bot that were made careless on purpose got the right
order: 0.01 when playing normally, 0.05 when slightly careless, 0.10 when careless. For bots that
predict in 0%, 30% and 60% of their choices, the average estimate after one battle was 20%, 26%
and 27%. So the order is right there too, but one battle isn't enough to be sure.

**Winning more because of it** is not shown for most of it. The bots had 0.04 to 0.08 s per choice:

| Switch | Opponent | With it | Without it |
| --- | --- | --- | --- |
| `--careless 50 --people no` | our bot, playing normally | 390.5 of 800 | 400 expected |
| `--careless 50 --people no` | careless, with 4 times our time | 351 of 400 | 347 of 400 |
| `--careless 50` | chooses like a person rated 1700, with 4 times our time | 182 of 200 | 182 of 200 |
| `--careless 50` | our bot, playing normally | 190.5 of 400 | 200 expected |
| `--bold 100` | our bot, playing normally | 196 of 400 | 200 expected |
| `--bold 100` | predicts in 40% of its choices | 331 of 500 | 302.5 of 500 |

An earlier version won only 142 of 320 games against a careful opponent, because it committed too
hard to the one choice it expected. Since then it expects no mistakes from a careful player.

`--bold` is the most promising one: 66% against 61%. But the difference is just inside what luck can
do, the second half of the test showed less of it than the first, and people predict far less often
than that test bot. So it stays off until games against people show more.

`--clues` was tested in another way. In 46 battles we compared the guessed items and Tera types with
the real ones. The guesses weren't better with it than without it.

All opponents here were bots. People make other mistakes and hide other surprises, so games against
people will decide.

The code is in `src/skill.cpp`, with `carelessChoice` and `boldChoice` in `src/search.cpp`.
