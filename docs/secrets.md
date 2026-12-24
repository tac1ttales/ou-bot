# What each player doesn't know

In a real battle, neither side knows everything. You see the opponent's six Pokémon, but not their
moves, items or Tera types, and they don't see yours. Two switches make ou-bot's search take
that seriously. Scouting (`--scout 8`) is on by default. Hiding our surprises (`--hide`) is off, because
it did not help in our matches: 253 to 257 with sample teams, 250 to 282 with wacky ones.

## The problem

The search plays thousands of short battles in its head. Without these two features it makes two mistakes:

- **It thinks the opponent can read our sets.** In its imagination they switch away from a move that
  we never showed. So a surprise looks worthless, and there is no reason to save one.
- **It thinks we can read theirs.** It guesses a full team for them, finds the best plan against that
  team, then does the same with another guess. In each search it already knows the answer, so finding
  out what they really have looks worthless too.

## `--hide N`: keep our surprises

Half of the imagined battles are played with our real team. In the other half, our team has one of N
other combinations of sets that fit everything the opponent has seen so far (`BattleView::disguise`). The
opponent gets **one** plan for all of these teams, because to them they look the same.

So they can't run from a hidden move. Once we use it, the imagined battle goes down a branch of its
own, where they do know it. That is how the search sees what a surprise is worth, and what it costs
to give it away early. Nobody had to pick a number of points for it.

In `tests/test_secrets.cpp`, Great Tusk has Overheat against a Scizor. If they know about it, Scizor
leaves 90% of the time and we win 50%. If they don't, it leaves 4% of the time and we win 74%.

## `--scout N`: find out theirs

N guesses of their team share one search. Our choice has to be good against all of them, until
something shows which one it is: the move they use, Leftovers healing, no damage from Stealth Rock.
After that, each case gets a plan of its own. A safe move that makes them show something is therefore
worth more, by exactly as much as the better plan gains.

Several versions of a team also mean that each one gets fewer tries. That made the first attempt no
better than searching one by one. So the versions learn from each other: what the search found out
about a switch or a move in one version counts, for up to `borrow` tries, in the others.

`--scout-trees 2` makes two such searches with half the time each. `--truth` sets how much of the
time `--hide` spends on our real team.

## Where it is

| File | What |
| --- | --- |
| `include/search.h` | the settings `disguises`, `truthTries`, `truthBelief`, `scout`, `scoutTrees` and `borrow` |
| `src/search.cpp` | `Tree` keeps separate notes for each version of a team. `seenAction` and `shownItem` decide what the other player notices, and `selectShared` lets versions learn from each other |
| `src/battle_view.cpp` | `disguise` makes the other versions of our team |

What it doesn't know: how much damage a move did also says something about the attacker's item and
training, and so does who moved first. The search ignores both clues for now.
