# The small neural network

When the bot looks ahead, something has to judge the positions it reaches: who is winning here?
Normally that is a formula ([training](training.md)): so many points for HP, so many for a burn,
added up. The neural network is a second way to answer the same question. It is off by default.

## What it can do that the formula can't

The formula adds up facts one at a time. The network looks at *combinations*, in four steps:

1. **Pairs.** Every Pokémon of ours meets every Pokémon of theirs. How much of its HP does our
   best attack take? Is it a knockout? Who is faster? Who can heal? A Pokémon that a Choice
   item has locked into one move only counts with that move.
2. **Pokémon.** Each Pokémon sums up its pairs, looks separately at the one in battle against it,
   and adds its own state: HP, status, the hazards it would step on, what its moves can do.
3. **Sides.** Each side sums up its Pokémon and adds facts such as boosts and screens.
4. **Both sides together** give a number that corrects the formula's opinion.

Each step multiplies its inputs by learned numbers, adds them up, and replaces everything below 0
by 0. That last bit matters: without it, the whole network would only be a longer formula.

## Why it learns from few battles

- It never sees a Pokémon's name. It sees "hits for 60%, is faster, can't heal". What it learns from
  one pair helps with every other pair, and one position has 36 of them.
- It starts as an exact copy of the formula and only learns what the formula gets wrong.
- It learns from the search as well as from who won. The search looks ahead, so its opinion is
  better than any quick glance, and there is one for every position instead of one per battle.
- Practice also saves positions that the search only imagined, and several guesses at the hidden sets.
  Those are most of what the network has to judge in a real game.

Besides HP, status and hazards, it sees how much PP the healing and attacking moves have left, how many of a
Pokémon's moves nobody has seen yet, and what the [long-term plan](game-plan.md) says. When the bot plays a team that
it has [practiced](mastery.md), or a [stall team](stall.md), the network corrects that knowledge instead of the formula.

## Try it

```
./build/oubot arena --vs search --team teams/smogon --vs-team teams/smogon --games 100 --parallel 2 --threads 1 --ms 300 --network on --vs-network off
```

Add `--moves on --vs-moves human` to use the second network as well (see below).

## Train it yourself

```
./build/nettool rounds --rounds 4 --games 3000 --out rounds
./build/nettool duel --network rounds/4-network.txt --moves rounds/4-moves.txt --ms 20 --games 1000
```

`rounds` repeats one loop. **The search teaches the networks, and the networks guide the search:**

1. The bot plays itself. Both sides have to guess the other's sets, as in real battles. Most choices take 800 search
   steps, but every third one takes 5,000, and those are kept: how good was the position, and which choices did the
   search spend its tries on?
2. Both networks learn to say that at a glance.
3. The next round plays with the new networks, so its games and its long searches are better.

A round of 3,000 battles takes about half an hour on 4 processor threads, 2 GB of disk, and up to 11 GB of memory
while learning. Fewer battles need less. `practice`, `learn` and `moves` do single steps of it. `duel` gives both players the same
*time*: the networks need longer per position, so the formula gets to look at more of them. The networks have to be
worth that.

## The second network: what to think about first

The search can't try everything, so a guide tells it where to start. Normally that is what strong
people do (`--guide 30`, see [human replays](human-replays.md)). `--moves on` swaps that guide for a
small network. It starts as an exact copy of the human guide, then learns from the bot's own long
searches where the guide points the wrong way.

The first version learned from 200,000 positions. It clearly beat having no guide (585 to 415), but not the human
guide (1,521 to 1,471); see [that experiment](experiments/2026-12-24-move-network.md). Today's version comes from
[four rounds](experiments/2026-12-25-network-rounds.md) and was only tested together with the first network.

It needs the human guide's file, so it works for Gen 9 OU only.

## The code

| File | Contents |
| --- | --- |
| `include/network.h` | what the network sees, and its shape |
| `src/network.cpp` | judging a position. Runs a few hundred thousand times per second, so it is written for speed |
| `src/network_trainer.cpp` | practice battles and learning. `addSlopes` is the heart of it |
| `src/fog.cpp` | what a player in a practice battle has seen of the other team |
| `src/network_main.cpp` | the `nettool` program |
| `tests/test_network.cpp` | swapping the sides must turn the answer around, and the slopes must be right |
| `src/move_network.cpp` | the second network: asking it, and teaching it |
| `data/networks/gen9ou-moves.txt` | the numbers the second network learned |
| `data/networks/gen9ou.txt` | the numbers it learned |
