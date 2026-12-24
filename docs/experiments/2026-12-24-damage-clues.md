# 2026-12-24: Does learning their sets from damage help?

> **Coming with the next version.** This is finished and tested, but the code in this repository does not have it yet.

## Setup

- **Our bot on both sides**, once with `--damage yes` and once with `--damage no`. Opponent memory and known teams off
- **Format and teams:** Gen 9 OU, Smogon's 20 sample teams. The set guesses leave these teams out on purpose
- **Battles planned:** 720, half from each seat. After those the result was too close to call, so another 720
- **Time per move and hardware:** 0.2 s, one thread, three battles at a time on 4 processor threads
- **Command to repeat it:** `./build/oubot arena --vs search --team teams/smogon --vs-team teams/smogon --memory off
  --known-teams off --games 45 --parallel 3 --threads 1 --ms 200 --damage yes --vs-damage no --seed 101`, then the
  same with `yes` and `no` swapped, and new seeds

## Are the guesses better?

We compared the guesses with the real teams, every turn, in 286 of these battles. Only opposing Pokémon that had
dealt or taken a hit count, because nothing changes for the others.

| | Without damage | With damage |
| --- | --- | --- |
| HP, average error | 3.5% | 1.7% |
| Attack | 10.6% | 8.6% |
| Defense | 6.9% | 2.8% |
| Special Attack | 3.0% | 1.3% |
| Special Defense | 5.5% | 2.0% |
| Speed | 8.2% | 4.6% |
| Right item | 82.6% | 85.6% |
| Right moves | 81.1% | 82.1% |

The real set explained 10,409 of the 10,410 hits, so the bot reads the damage correctly. In 60 Champions battles between
players who chose at random it was 1,849 of 1,850, and the errors fell by similar amounts.

## Does it win more?

| Battles | Wins | Losses | Ties | Crashes or refused choices | Win rate (95% interval) |
| --- | --- | --- | --- | --- | --- |
| First 720 | 376 | 342 | 2 | 0 | 52.4% (48.7 to 56.0) |
| Second 720 | 390 | 330 | 0 | 0 | 54.2% (50.5 to 57.8) |
| Together | 766 | 672 | 2 | 0 | 53.3% (50.7 to 55.8) |

An earlier version, which tried 300 sets and never more, won 147 of 273. It is not in the table.

## What it means

A small but probably real gain, so it is on by default. It is smaller than the better guesses might suggest. These
teams mostly use common sets, which the bot already guessed well.

## What it does not show

- How much it helps against surprise sets, where it should matter most.
- How it does at 3 seconds per choice, against Foul Play, or against people.
- Whether it wins more in Champions. Only the guesses were checked there.
- Because we looked at the first 720 before adding more, the interval for both together is slightly too narrow.
