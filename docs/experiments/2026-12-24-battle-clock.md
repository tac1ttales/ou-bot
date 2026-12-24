# 2026-12-24: Can the bot play five long games without losing on time?

## Setup

- Five Gen 9 OU games at once between stall teams, which make very long battles
- 3 seconds of thinking per choice, with the battle clock on, on a local server

## Result

| Test | Result |
| --- | --- |
| Before the fix | One of five games was lost on time, at turn 222 |
| After the fix, 45 seconds plus 3 seconds per turn | No game went below 38 seconds, up to turn 92 |
| The same again, with longer games | One game finished after 363 turns and never had less than 38 seconds left. The other four were past turn 295 without a loss on time |

The game that ran out of time was waiting for four others that still had plenty. Now all games think shorter when one of them runs low.

## What it does not show

The computer restarted before the other four games ended, so we don't know how they would have finished.
