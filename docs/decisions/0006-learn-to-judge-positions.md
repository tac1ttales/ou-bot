# 0006. Keep the search, and learn how it judges positions

- **Date:** 2026-12-24
- **Status:** Accepted

## Situation

The project owner wants something at least a little original, that can beat the top bots while training on far fewer games and with far fewer resources. [Record 0003](0003-bot-approach.md) proposed starting from Metamon's large Kakuna network instead.

## Decision

Keep the search, and improve how it judges a position in steps:

1. Learn the numbers in the formula from the bot's own games. This is done.
2. Replace the formula with a small neural network, but only once that wins matches. The network exists and is [off for now](../experiments/2026-12-24-features-left-off.md).

We record how many games each version learned from, to compare strength with training.

## Options we turned down

- **Starting from Kakuna.** Its 142 million parameters are far more than this approach needs, and the result would be less our own.
- **Self-play from zero with a large network.** The strongest bots report hundreds of millions of games or more.

## What this costs us

The formula only sees what a person chose to include. A small network may also stay below what a large one can reach.
