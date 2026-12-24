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
- Practice also saves positions that the search only imagined. Those are most of what the network
  has to judge in a real game.

## Try it

```
./build/oubot arena --vs search --team teams/smogon --vs-team teams/smogon --games 100 --parallel 2 --threads 1 --ms 300 --network on --vs-network off
```

While the network is on, the weights are not used at all, so nothing counts twice.

## Train it yourself

```
./build/nettool practice --games 7000 --network on --explore 10 --out positions.bin
./build/nettool learn --from positions.bin --out my-network.txt
./build/nettool duel --network my-network.txt --explore 10 --vs-explore 10 --ms 20 --games 1000
```

- `practice` plays battles in our own simulator and saves every position. It uses all processor
  threads and saves as it goes. 7,000 battles take about 1 GB of disk and, while learning, 4 GB of memory.
- `learn` keeps every tenth battle aside and reports how wrong the network is on those.
- `duel` gives both players the same *time*. The network needs longer per position, so the
  formula gets to look at more of them. The network has to be worth that. Both sides see
  everything here. Gains measured that way shrink a lot in real battles, where teams are hidden,
  so an arena match has the last word.

## The second network: what to think about first

The search can't try everything, so a guide tells it where to start. Normally that is what strong
people do (`--guide 30`, see [human replays](human-replays.md)). `--moves on` swaps that guide for a
small network. It starts as an exact copy of the human guide, then learns from the bot's own long
searches where the guide points the wrong way.

It learned from 200,000 positions that the first network's practice had already produced, so it cost
no extra battles. It clearly beats having no guide (585 to 415), but not the human guide (1,521 to
1,471), so it is off. See [the experiment](experiments/2026-12-24-move-network.md).

```
./build/nettool moves --from positions.bin --out my-moves.txt
./build/oubot arena --vs search --team teams/smogon --vs-team teams/smogon --games 100 --parallel 2 --threads 1 --ms 300 --moves my-moves.txt --vs-moves human
```

It needs the human guide's file, so it works for Gen 9 OU only.

## The code

| File | Contents |
| --- | --- |
| `include/network.h` | what the network sees, and its shape |
| `src/network.cpp` | judging a position. Runs a few hundred thousand times per second, so it is written for speed |
| `src/network_trainer.cpp` | practice battles and learning. `addSlopes` is the heart of it |
| `src/network_main.cpp` | the `nettool` program |
| `tests/test_network.cpp` | swapping the sides must turn the answer around, and the slopes must be right |
| `src/move_network.cpp` | the second network: asking it, and teaching it |
| `data/networks/gen9ou-moves.txt` | the numbers the second network learned |
| `data/networks/gen9ou.txt` | the numbers it learned |
