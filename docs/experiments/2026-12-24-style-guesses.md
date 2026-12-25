# 2026-12-24: Does the opponent's playstyle tell us their hidden sets?

*Later the same day we did build a wider version of this idea: [frameworks](2026-12-24-frameworks.md).*

## Question

The team builder can now read a playstyle, such as rain or stall, from six Pokémon. The same Pokémon often
carries something else in a stall team than in a hyper offense team. Should the bot use that when it
guesses hidden items, moves and Tera types during a battle?

## Setup

- **Teams:** 914 sample and tournament teams with known sets, 658 different ones
- **Test:** learn from four fifths of the teams how often each Pokémon carries something, once overall and
  once per playstyle. Then see how much chance each way gives to what the other teams really carried
- **How much could it be worth?** 400 battles in our own simulator at 20 ms per choice, between a bot that
  sees every set and the normal one that guesses. Stopped after 400 of 1,000, because the answer was clear

## Result

| Chance given to the truth | Without playstyle | With playstyle |
| --- | --- | --- |
| Item | 50.5% | 53.7% |
| Tera type | 62.9% | 66.0% |
| Has this move or not | 81.9% | 82.3% |

The bot that saw every set won 273, lost 126 and tied 1 (68%).

## What it means

Knowing everything is worth 18 points of win rate. The playstyle closes about a twentieth of the gap in
what we know, so it could add about one point at the very most, and probably much less. We would need more than
ten thousand battles to see that. So we did not build it. Playstyles stay where they do help: in building and choosing teams.

## What it does not show

- Many tournament teams differ in only one Pokémon, so teams in the test resemble teams we learned from.
  The real gain is smaller than the table says.
- Whether a playstyle can help the long-term plan. The plan already works out who wins one-on-one from the
  actual Pokémon, which says more than the name of a style.
