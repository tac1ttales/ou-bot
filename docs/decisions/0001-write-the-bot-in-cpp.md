# 0001. Write the bot in C++

- **Date:** 2026-12-24
- **Status:** Accepted

## Situation

The bot needs a language.

## Decision

The bot is written in C++. Searching ahead and simulating many battles both reward fast code.

Showdown's own server, used for local testing, stays as it is.

## Options we turned down

Existing bot tools in other languages could give a quicker start.

## What this costs us

- More of the groundwork, such as talking to the server and tracking the battle, has to be written here.
- If a neural network is used later, connecting its training tools to C++ is extra work.
