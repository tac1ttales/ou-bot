# 2026-12-24: Can the bot learn by itself which moves to think about first?

## Setup

- **Our bot:** the code that this file came with, `--moves on`
- **Opponent:** the same bot with the human guide, and the same bot without a guide
- **Format and teams:** Gen 9 OU, Smogon sample teams and tournament teams, sets hidden, sides swapped
- **Battles planned:** 1,000 for each row
- **Time per move and hardware:** 20 ms on one thread, 4 battles at once, in our own simulator. Judged by the weights, not by the first network
- **Command to repeat it:** `duel` with the sets hidden, seeds 401 to 404

## Result

| Opponent | Strength of our guide | Wins | Losses | Ties | Win rate (give or take 3.1) |
| --- | --- | --- | --- | --- | --- |
| human guide, 30 | 30 | 506 | 490 | 4 | 50.8% |
| human guide, 30 | 60 | 512 | 486 | 2 | 51.3% |
| human guide, 30 | 15 | 503 | 495 | 2 | 50.4% |
| no guide | 30 | 585 | 415 | 0 | 58.5% |

## What it means

Having a guide helps a lot. Whose guide hardly matters: the three matches against the human one come
to 1,521 won and 1,471 lost (50.8%, give or take 1.8). The network does predict the search's choices
better (error 1.61 instead of 1.76, where 0.95 is the least possible), but that wins few battles, if any.
It stays off.

## What it does not show

How it does at real thinking time, on the server, against Foul Play, or together with the first network.
