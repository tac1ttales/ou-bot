# 2026-12-24: The first playable bot

## Done

- ou-bot plays complete Gen 9 OU and Champions OU battles on a local server.
- Played the [first Gen 9 OU batches](../experiments/2026-12-24-gen9-ou-first-batches.md): 23 won and 27 lost against Foul Play, and at most 2 losses in 40 against each simpler bot.
- Merged the Champions work into the shared core.
- Brought all the code into this repository. It builds here and all 5 tests pass, including 5,966 damage cases checked against Smogon's calculator.
- Wrote guides for [running a local server](../local-server.md) and for [playing Foul Play](../foul-play.md).

## Problems, and what fixed them

- **Illegal teams.** At first 135 of 300 generated teams were illegal: they had banned Tera Blast, Roaring Moon, or an event-only Greninja. The data exporter now drops these.
- **The server crashed on its first start.** The npm version lacks two folders, `logs/repl` and `config/chat-plugins`. The setup guide now creates them.
- **Wrong damage numbers.** The damage test exposed mistakes in Soul Dew, Mold Breaker against Levitate, Pixilate with Tera Blast, and Heavy Metal. All are fixed.
- **Stalled runs.** Two runs against Foul Play stopped between battles because a challenge got lost. The bot now waits 3 seconds first.

## Learned

- Testing against another program's answers finds mistakes that are easy to miss by reading.
- In its lost battles against Foul Play, the bot sometimes terastallized on turn 1 for little gain, and it lost several very long battles.

## Next

- A fairer rematch with Foul Play, using its author's own set collection.
