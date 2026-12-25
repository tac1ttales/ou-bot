# 2026-12-24: Should the bot care about running out of PP?

## Question

Every move can only be used a number of times, its **PP**. The bot counted PP for both sides and knew that an empty
move can't be used. But when it judged a position, a Pokémon whose only healing move was empty counted as much
as one with plenty left. Long games were its weakest on the ladder. Does it help to look at PP?

## What we measured

We let the bot play itself and looked at 155,000 positions: how much more often does a side lose when moves
of its living Pokémon are empty or nearly empty, with everything else the same?

| Situation | Points | Give or take |
| --- | --- | --- |
| An attack is empty | -33 | 15 |
| An attack has 1 or 2 uses left | -30 | 21 |
| A healing move is empty | -44 | 14 |
| A healing move has 1 to 3 uses left | -24 | 14 |

A healthy Pokémon is worth about 135 points. So an empty healing move costs about a third of a Pokémon.
We gave the bot somewhat smaller numbers, because the measurement is rough, and larger ones for endgames, where it matters more.

## Does it win more?

711 won, 685 lost, 4 tied against the same bot without it (30 ms per choice, hidden sets). **No gain shown**, but
no loss either. That fits: most battles end long before anything runs out. It stays on, because it is right and costs
no time.

## What it does not show

- Long games against people who stall. The ladder will tell.
- The opponent's hidden moves are guessed, and so is how much PP they have left.
