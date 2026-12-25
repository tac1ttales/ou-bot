# 2026-12-25: How did the next 55 ladder games go?

## Question

The [first 31 public games](2026-12-24-first-ladder-games.md) went 24 to 7. How does the
[complete version](2026-12-24-complete-version.md) do on the ladder, and why does it lose?

## Result

**42 won, 13 lost.** That is 76%, with a likely range (95%) of 64% to 86%.

The same version went on to 66 wins in its first 86 games. The causes below are from the first 55.

The two groups of games can't be compared directly. On the ladder you meet stronger players as your rating rises, so the same
bot wins less often later. These games don't show whether the new version is better than the old one.

## Why were 13 games lost?

| What decided it | Games |
| --- | --- |
| The bot misread the battle | 2 |
| A freeze, a critical hit or missed attacks at a bad moment | 5 |
| Switched back and forth through Spikes | 2 |
| One sturdy Pokémon that heals beat the last three | 1 |
| Something else, such as losing the first matchup | 3 |

We sorted them by looking at each game. Most have more than one cause, so take the groups as a rough picture.

**The two misreadings are fixed:**

- **Revival Blessing.** The opponent brought a fainted Kyurem back. The bot still counted it as knocked out, so it believed it had won
  while Kyurem beat its last four Pokémon. The same mistake could also stop the whole program.
- **Flash Fire.** This ability makes a Pokémon immune to Fire. The bot used Fire Punch, saw that it did nothing, and used it again. The
  message came in a form that the bot didn't understand.

**Not fixed yet:**

- **A Pokémon that heals and gets sturdier.** A lone Corviknight with Iron Defense and Roost beat three of ours. The bot said 93%. We
  played the position out 60 times with a guessed set, and it won 78%.
- **Too much switching.** In one game Gholdengo fell from 54% HP to 17% in five turns, mostly by switching into Spikes.

## Is it still too sure of itself?

When it said 95% or more at least four turns before the end, it won 22 games and lost 3. One of the 3 was the Revival Blessing
mistake, and one was a freeze. In the first games it was 12 won and 3 lost (15 games).

## What we learned

A bug that never shows up in practice games can still lose real ones. Both misreadings now have a test that fails on the old code,
so they can't come back unnoticed.
