# 0003. Which approach the strong bot uses

- **Date:** 2026-12-24
- **Status:** Replaced by [0006](0006-learn-to-judge-positions.md)

## Situation

Strong bots mostly follow one of two routes: searching ahead from the current turn, or a neural network trained by playing against itself. The [research notes](../research/existing-bots.md) compare them.

## Proposal

Train a network by self-play, starting from Metamon's open Kakuna model, and add a short search when it plays. The highest OU results found came from self-play bots.

The first version did not wait for this. It uses search without a network, which is enough to test the connection, the battle tracking and the measurements.

## The main alternative

Search without a network. Foul Play does this and reports a top 100 peak. It needs no training, and most of the work is C++. Its reported peak is lower than the best self-play bots'.

## What to settle before accepting

- How much money and computer time training may use. One Random Battles bot reports about $280, and OU will probably cost more.
- Whether a fast, accurate Gen 9 OU simulator can be built or reused.
- How a network trained elsewhere would run inside the C++ bot.
