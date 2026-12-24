# 2026-12-24: Priority moves in the plan, and separate numbers for endgames

## Question

Seven public ladder games were lost. In several, the bot was too sure of itself near the end, and a slow
Kingambit with Sucker Punch turned the game around. The project owner also asked whether the bot knows about
**priority moves**, moves that go first even when the user is slower. The search did, but the long-term
plan did not: it decided who moves first by speed alone. Does the bot get better when we fix that, and
when it judges endgames with numbers of their own?

## What changed

- **Priority in the plan.** The slower Pokémon now wins a duel when a move such as Sucker Punch or Bullet
  Punch is enough for the last bit of HP. Someone about to fall also gets a last hit in.
- **Endgame weights** (`--late`). With 6 or fewer Pokémon left in total, positions are judged with
  their own list of numbers, `data/weights/gen9ou-late.txt`. From 8 down to 7 the two lists are mixed, so that nothing jumps.
- **Playing it out** (`--playout`). Near the end, half of the judgement comes from quickly playing the
  position on for ten turns. Off, see below.

## How well does it predict the winner?

The bot played itself 18,000 times with real teams. A fifth of those battles was kept aside. For each position in
them we asked the formula who would win. The error is 0.693 for a coin flip, and lower is better.

| Positions | Before | With priority | And learned again | And endgame weights |
| --- | --- | --- | --- | --- |
| All 932,294 | 0.4864 | 0.4836 | 0.4813 | |
| At most 6 Pokémon left | 0.3289 | 0.3203 | 0.3155 | 0.3126 |

For comparison: 17,000 extra practice games with the old formula once improved the error by 0.0001.

## Does it win more?

In our simulator, with hidden sets and the same time per choice, seats swapped:

| What | Won | Lost | Tied | Time per choice |
| --- | --- | --- | --- | --- |
| Priority alone | 501 | 493 | 6 | 40 ms |
| Priority and endgame weights | 355 | 345 | 0 | 40 ms |
| Playing endgames out | 199 | 198 | 3 | 60 ms |

So **no gain is shown against ourselves**. We keep the first two anyway: they fix something that was simply wrong, they
cost almost no time, and both sides of these matches are our own bot, which rarely sets
the traps that people do. Playing out costs an eighth of the search and stays off.

In one lost position, an opponent that stalls by script was beaten in 53 of 60 games with playing out, and in 35 of 60 without.
That is one position, so it doesn't count as proof, but it is worth another look.

## What it does not show

- Results against people. That needs new ladder games.
- The duels still ignore healing moves such as Recover.
