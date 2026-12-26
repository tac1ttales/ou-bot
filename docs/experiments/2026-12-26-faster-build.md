# 2026-12-26: How much does a faster program help?

## Question

The rules added since 2026-12-25.2 made the bot about 15% slower: 30,200 positions per choice instead of 35,700 at 0.2 s. Can we get that
back without changing how it plays, and is it worth it?

## What was tried

One thread, the same positions each time:

| Build | Positions per second | Same choices as before |
| --- | --- | --- |
| Normal (`-O3`) | 151,000 | - |
| All files compiled as one (`-flto`) | 150,000 | yes |
| For this processor (`-march=native`) | 159,000 | nearly |
| The compiler watches the bot think first (`-fprofile-use`) | 175,000 | yes |
| The last two together | 188,000 | nearly |
| Eight numbers at once in the long-term plan instead of six | no change, thrown away | yes |

The fourth row is called profile-guided optimization. [The setup guide](../local-server.md#a-faster-build) explains it in plain words.
`./scripts/build_fast.sh` does the best combination. A later measurement with `oubot speed` gave 147,000 and 196,000.

## What it is worth

- **Only the thinking time differs** (30 ms against 40 ms per choice, our simulator, hidden sets): 990 to 910, which is 52%, with a likely range of 50 to 54%.
- **On the server**, at 0.2 s with the same teams, the fast build of the new code won 83, lost 75 and tied 1 against version 2026-12-26.1. Too few games to show more.

## What it means

A small gain that costs nothing but two minutes of building. It is not a way to a much stronger bot: a third more thinking wins about one more game in fifty.
