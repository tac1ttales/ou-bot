# 2026-12-24: Teams of its own, and a Foul Play rematch

## Done

- ou-bot now [builds its own teams](../meta-teams.md) when it starts, from Smogon's usage statistics. It makes strong teams, wacky teams or a mix.
- Tested the built teams: they [won 117 of 200](../experiments/2026-12-24-built-teams.md) against Smogon's sample teams, with our bot on both sides.
- Played a [rematch against Foul Play](../experiments/2026-12-24-foul-play-rematch.md) with its author's own set collection: 20 won, 30 lost.
- Added [tournament teams](../meta-teams.md#tournaments-and-top-players) as a second source for the builder.
- Fixed replay pages that were missing move effects.

## Problems

- The npm version of the Showdown server (0.11.11) refuses some items that Champions teams use. The [server guide](../local-server.md) now explains how to get a newer version.

- The simulator remembered the numbers of two moves from the first format it loaded, so a program that used both formats could use the wrong move. Fixed.
- In the first live battle on the project owner's computer, pressing Ctrl+C to copy the battle's address stopped the bots. The program and the [server guide](../local-server.md) now say how to open it safely.

## Learned

- Tournament data gave [no measurable gain](../experiments/2026-12-24-tournament-data.md): 254 of 400 battles won with it, 266 of 400 without.
- Building teams and testing them beats picking popular Pokémon at random.
- Usage trends do not simply continue. Extending last month's change predicted the next month worse than assuming nothing changes, so the builder does not use trends.
- One-against-one duels say little about how a Pokémon does on the ladder, so practice battles make the final choice of team.

## Next

- Close the gap to Foul Play.
