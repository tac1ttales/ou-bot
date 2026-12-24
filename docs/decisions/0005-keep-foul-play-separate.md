# 0005. Keep Foul Play as a separate program

- **Date:** 2026-12-24
- **Status:** Accepted

## Situation

Foul Play is a strong open-source Showdown bot and a much better test than scripted opponents. Its GPL-3.0 license would also apply to ou-bot if we distributed it with Foul Play's code inside.

## Decision

Foul Play runs as its own program in its own folder. The two bots only meet on the local server, and none of its code is copied into this repository.

## Options we turned down

Building on its code. That would bring its license along, and leave less of the bot to write ourselves.

## What this costs us

Testing against it needs a [separate setup](../foul-play.md).
