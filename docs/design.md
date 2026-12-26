# How the parts of the bot fit together

ou-bot has many features that could pull in different directions. This page says which part
each one belongs to, who decides when two disagree, and how a new one is allowed in.

## One decision, step by step

| Step | Question | Decided by | Features that take part |
| --- | --- | --- | --- |
| 1. Belief | What could their hidden sets be? | `BattleView::sampleWorld`, `SetPredictor` | opponent memory, known teams, set guesses, frameworks, damage clues, surprises, disguises |
| 2. Their play | What will they choose? | `Expectation`, `SearchOptions::expected`, `guide` | prediction of this player, human move model, opponent profile |
| 3. Time | How long do we think? | `Pace` (`pace.h`) | close calls, deep endgames, key turns, battle clock |
| 4. Judging | Who is ahead in this position? | **one** judge: the weights or `SearchOptions::judge` | learned weights, neural network, win-condition plan, per-team weights |
| 5. Search | Which choice wins most often? | `search()` | the search guide, scouting, hiding surprises |
| 6. Final pick | Which of the equally good choices? | `SearchBot`, with the influences' wishes | varied play, and anything else that only has a wish |

Information only flows down this table. A later step never changes an earlier one.

## Who wins when two features disagree

1. **A legal move in time comes first.** The battle clock (`longestThink`) limits everything else.
2. **What was seen beats what was guessed.** A revealed move beats memory, memory of this opponent
   beats memory of other people, and that beats statistics.
3. **This opponent beats the average person.** The human model says what people usually do. The
   opponent profile adjusts that when it has enough evidence, and otherwise leaves it alone. They
   give one combined prediction, not two.
4. **Exactly one judge.** Weights and neural network never add up. If the network is on, it replaces
   the weights. A plan or anything else that changes what a position is worth has two options:
   become a weight in `evaluation.h`, so that training finds its size next to all the others, or an
   input of the network. A fixed bonus on top would count the same thing twice.
5. **Mastered teams** add points on top of the general weights, only with a practiced team. While the
   network judges, it corrects them like it corrects the weights. Lessons from losses correct those points and nothing else.
6. **The search beats the wishes.** Varied play and other wishes can only choose between
   moves whose win chance is within 2 points of the best. All wishes together are limited to 2
   points (`kMostNudge`), so they can cancel out but never pile up.
7. **Nobody takes extra time.** A feature may say that a turn matters (`Influence::stakes`). `Pace`
   decides, and can only spend what easier turns saved.

## What is switched on

| Feature | Switch | Default | Why |
| --- | --- | --- | --- |
| Learned weights with the long-term plan | `--weights`, `--plan` | on | 505 won, 394 lost, 1 tied on the server |
| Separate weights for endgames | `--late` | on | predicts winners better, but even in matches together with priority moves in the plan: 355 to 345 ([experiment](experiments/2026-12-24-priority-and-endgames.md)) |
| Moves that run out of PP | weights `attack_empty` and so on | on | 711 to 685: no gain shown, but it costs nothing ([experiment](experiments/2026-12-24-power-points.md)) |
| Human replays guide the search | `--guide` | 30 | about 54% of 1,900 games |
| Scouting | `--scout` | 8 | 755 to 612 and 4 ties on the server (55%), listed first in about half of the games |
| Predicting what this opponent does now | `--reply` | 0 (off) | better choices against what people really did, but no gain against bots. A ladder trial has to decide ([how](predicting-opponents.md)) |
| Set guesses that explain the damage | `--damage` | on | 766 to 672 and 2 ties on the server (53%) |
| Looking for reasons when a move does something unexpected, and not repeating what doesn't work | `--surprises` | on | even in matches, 153 to 146 and 1 tie, but much better guesses at items in 1,600 battles between people ([how](surprises.md), [experiment](experiments/2026-12-25-surprises.md)) |
| Seeing through Zoroark's disguise | `--surprises` | on | 170 to 128 and 2 ties when both teams have a Zoroark (57%) ([how](disguise.md), [experiment](experiments/2026-12-26-disguise.md)) |
| Set guesses that fit the framework of their whole team | `--frameworks` | on | much better guesses at what people carry, but even in matches: 993 to 1,005 and 3 ties. On because the project owner asked for it and it costs nothing ([experiment](experiments/2026-12-24-frameworks.md)) |
| Points for strong team styles: weather, terrain, Regenerator, healing, lasting hazards, screens | `--styles` | on | predicts winners better, but no gain proven in matches: 303 to 295 alone, 1,007 to 959 on the server together with the next row. On because the project owner asked for it and it costs almost nothing ([experiment](experiments/2026-12-25-team-styles.md)) |
| Plan ready for each weather and terrain that somebody can bring | `--plan-fields` | on | 613 to 585 and 2 ties with weather and terrain teams (51%). On because the old way calculated with the wrong weather |
| Expecting their Terastallization, learned from replays | part of `--guide` and the set guesses | on | much better guesses at when and into what, but even in matches: 603 to 596 and 1 tie. On because it costs nothing ([how](tera.md), [experiment](experiments/2026-12-25-tera.md)) |
| Opponent memory, known teams | `--memory`, `--known-teams` | on | 232 of 400 with it, 211 without |
| Leads: theirs depends on our team, and ours that keep failing are avoided | `--lead-teams`, `--lead-results` | on | their leads are guessed slightly better; for ours a gain of up to 1 point is calculated, not measured ([experiment](experiments/2026-12-26-regulars.md)) |
| Expecting their old choices again | `--habits` | off | 144 of 300 with it, 186 of 300 without ([experiment](experiments/2026-12-25-old-choices.md)) |
| Strong teams, a wacky one only when exceptional | `--style` | best | 293 of 500 against half strong, half wacky ([experiment](experiments/2026-12-24-strong-teams.md)) |
| Teams from the pool that `grow` improves | `--team` | on | 557 of 1,000 against freshly built teams ([experiment](experiments/2026-12-24-team-pool.md)) |
| Hiding our surprises | `--hide` | off | no gain: 253 to 257 with sample teams, 250 to 282 with wacky teams |
| Extra time on close turns, deeper endgames | `--pace`, `--endgame` | off | 84 to 89 |
| Sacrifices and setting up in the plan | `--sacrifices` | off | 407 to 389 and 4 ties: no gain shown ([experiment](experiments/2026-12-25-sacrifices.md)) |
| Safer moves between equally good ones | `--safe` | off | 479 to 521: no gain shown ([experiment](experiments/2026-12-25-luck.md)) |
| [Leaving circles](luck.md#going-in-circles) when ahead | `--circles no` | on | ties while ahead: none in 60 stall battles with it, 10 in 120 without; no effect on ordinary battles ([experiment](experiments/2026-12-25-luck.md)) |
| Playing endgames out quickly | `--playout` | off | 199 to 198 and 3 ties |
| [Master teams](masters.md), with what the bot learned by practicing them | `--team masters`, `--mastery` | on | 338 of 600 against the bot's own pool. With the same four teams on both sides, practice won 339 of 600 |
| Knowledge about [playing stall](stall.md), for every stall team without practice of its own | `--style-practice` | on | 69.2% instead of 63.6% in about 500 simulator battles ([experiment](experiments/2026-12-25-stall.md)) |
| Lessons from losses | `--lessons` | off | no gain in games: 68.5% with them, 68.2% without |
| Neural network instead of the weights | `--network` | off | 1,496 to 1,311 with hidden sets (53%), but the same 67 to 33 against Foul Play as without it. While it is on, the weights that `train` improves are not used |
| A long pause now and then, in public games only | `--long-pause` | 3 | for looks, not strength: 10 to 30 seconds, and only with a nearly full battle clock ([how it works](ladder.md#long-pauses)) |
| Waiting before it clicks, in public games only | `--click-delay` | 50 | for looks, not strength: costs no thinking time with up to 3 games at once ([how it works](ladder.md#waiting-before-it-clicks)) |
| Expecting careless mistakes | `--careless` | off | no gain in three matches |
| Expecting bold predictions | `--bold` | off | helps only against somebody who predicts a lot |

The first three were also tested together, see [the experiment](experiments/2026-12-24-hidden-sets.md).

## How to add a feature

- **Final pick or key turns:** write a class that inherits from `Influence` (`influence.h`), with
  `nudge` or `stakes`. Pass it to `makeBot`. Don't edit the pick in `bots.cpp`.
- **Judging:** a new entry at the **end** of the list in `evaluation.h` that starts at 0, or set
  `SearchOptions::judge`.
- **Their play:** return the choices they are likely to make through `SearchOptions::expected`.
- **New files** for the feature itself. In shared files, only the lines that connect it.
- **A switch** in `main.cpp`, off by default, with a `--vs-` twin for the arena, so it can play
  against the version without it.

## How it gets switched on

1. **Alone:** it plays the current default version at equal thinking time, on the local server, with
   `--memory off --known-teams off` unless it is about those.
2. **Together:** the whole bot with it plays the whole bot without it. Only a win here switches it on.

A feature that doesn't win stays in the code with its switch off, and its result is written down.

```
./build/oubot arena --vs search --team teams/smogon --vs-team teams/smogon --games 300 --parallel 2 --threads 1 --ms 200 --vs-NEWSWITCH off-value --NEWSWITCH on-value
```

Use half as many parallel battles as you have processor threads, because both bots think at once.
Tests with few search steps mislead: gains at 256 steps shrank a lot at real thinking times.
