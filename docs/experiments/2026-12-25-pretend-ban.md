# 2026-12-25: What if Zamazenta were banned?

## Setup

- **Question:** When a ban hits our teams, does the bot find new ones by itself, and are they any good?
- **The pretend ban:** Zamazenta. It was on three of the six teams in the pool, on three of the four master teams, and
  on a quarter of all ladder teams. We added it to the ban list in our own copy of Showdown.
- **Then:** the steps of [Bans](../meta-teams.md#bans): drop the illegal teams, renew the data, `oubot grow`
- **Matches:** our search bot on both sides, 0.1 seconds per move, one thread, hidden sets, on a local server with the ban
- **Seats:** half of the games from each side
- **Format:** `gen9ou`

## Result

**Refused teams.** We let the bot search for a game with the old teams. The server refused the one with Zamazenta, and the bot
started the game with another team right away. Before this change, it would have tried the same search again
and stopped after three refusals.

**New teams.** Three pool teams were left. In about ten minutes on four processor cores, the bot added four: three it built itself
and one that a tournament player had published. How the four did, without the older teams helping them:

| Against | Won | 95% range |
| --- | --- | --- |
| Smogon's 14 sample teams that are still legal | 211 of 400, 53% | 48 to 58% |
| Our three older teams that survived the ban | 206 of 400, 52% | 47 to 56% |

So the new teams are about as good as the ones we already had, and at least close to teams that experts recommend.
400 battles cannot show more than that.

## What this does not show

- The bot still used statistics from a metagame with Zamazenta. After a real ban, people change their teams within
  days, and the weekly update has to catch up with that.
- Only one master team survives this ban. The new teams start without the practice that master teams get, until
  `oubot masters` has run for them.
- Both sides were our own bot. Against people, a brand-new team may do better or worse.
- We did not try a ban of a move or an item on the server. The same check finds those.
