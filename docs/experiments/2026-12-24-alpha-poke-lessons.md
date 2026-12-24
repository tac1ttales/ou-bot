# 2026-12-24: Do our guesses break down where alpha-poke's did?

## Question

alpha-poke was another Gen 9 OU bot with search and a small neural network. Its page no longer opens, so we
could not read its code or play against it. One of its public notes ([issue 41](https://github.com/freiz/alpha-poke/issues/41),
read from a stored copy) says that it lost a game it was leading because Roaring Moon had just been
unbanned: it had no sets for it, so seeing who moved first told it nothing. Can that happen to us?

## Setup

- All 94,974 Pokemon at team preview in our 7,933 human replays from December 2026, counted by species.
- For each species, 60 invented Pokemon with a common set and 60 with unusual Speed training. The guesser
  is told roughly how fast it is, as it would be in a battle. Does its guess agree?

## Result

| | Before | After |
| --- | --- | --- |
| Guess contradicts the speed we saw, common sets | 0.87% | 0.04% |
| Guess contradicts the speed we saw, unusual Speed training | 23.63% | 0.00% |
| Guess has no moves at all (share of Pokemon seen) | 0.237% | 0.000% |

After 12 tries the guesser used to keep its last guess, even a contradicting one. Now it changes that
guess: first the training, then the nature, then the item. A Pokemon without any known sets now gets
common attacks of its own types. These are not checked against what it can really learn.

Roaring Moon itself is banned again. It was on 25% of teams in November and on none in December.

## What it does not show

- Whether the bot wins more. The effect on wins is probably too small for a few hundred games to show.
- How often people really use unusual Speed training. The 23.63% is for invented cases.
