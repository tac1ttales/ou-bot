# How the bot remembers opponents

A strong player gets better against you with every game, because they learn your teams. This is
how ou-bot does the same, and how it avoids being learned.

## What it remembers

`accept`, `challenge` and `ladder` save every game in the `logs` folder and read that folder when
they start. For each player the bot then knows:

- **their teams:** the six Pokémon, and every move, item, ability and Tera type they showed
- **their leads:** which Pokémon they sent out first
- **how they act:** what they did when the same two Pokémon faced each other before, and how
  often they switch at all. The bot keeps this but doesn't act on it, see
  [below](#why-it-doesnt-expect-old-choices-again)
- **how carefully they play**, and what they do too often or too rarely, with any team:
  [skill.md](skill.md)

It also knows about 900 teams that people have published: Smogon's sample teams and teams from
tournament replays. It recognizes those no matter who plays them.

All of this stays on your computer. It only uses names, so a player who changes their name is a
stranger again. Git ignores the `logs` folder.

## Recognizing a team

At team preview the bot compares the six Pokémon with every team it knows. The battle's log says
what it found, for example:

```
## team recognized: 6 of 6 Pokemon as in this player; 3 earlier games against this player
```

People change their teams, so a known set is a hint and not a fact. We compared 894 tournament
teams with each other to see how much stays the same:

| Pokémon in common | same item | same Tera type | same moves |
| --- | --- | --- | --- |
| 6 of 6 | 91% | 80% | 89% |
| 5 of 6 | 67% | 51% | 74% |
| 4 of 6 | 57% | 45% | 66% |

The bot thinks about several possible versions of the opponent's team at once. In each one, every
known item, Tera type and move is kept or replaced at random, so that changes appear as often as
in the table. It also adjusts during the game:

- When a Pokémon shows a move or item that doesn't fit the known set, the rest of that set is
  trusted less.
- When the Pokémon that set Stealth Rock was replaced, a teammate may do it now. That happened in 12
  of 30 such pairs of teams.

Does it work? We hid the newest 299 tournament teams and let the bot guess them from the 595 older ones:

| Best match | Teams | Item guessed right | Tera type | Moves |
| --- | --- | --- | --- | --- |
| 6 of 6 | 96 | 77%, was 55% | 51%, was 44% | 76%, was 66% |
| 5 of 6 | 73 | 56%, was 54% | 39%, was 38% | 65%, was 64% |
| 4 of 6 | 100 | no real change | no real change | no real change |

So recognizing the same team helps a lot, and a similar team only a little.

## Does it win more games?

We played the same 200 pairings of teams several times: search bot against itself, 0.06 s per choice.
The bot knew one earlier game against each opponent.

| What the opponent brought | With memory | Without memory |
| --- | --- | --- |
| the same team again | 116.5 of 200 | 102 of 200 |
| the same six Pokémon, two of them with another set | 115.5 of 200 | 109 of 200 |
| **together** | **232 of 400 (58%)** | **211 of 400 (53%)** |

A tie counts as half. The difference points the right way, but with 400 games it could still be luck.
An earlier test with 150 pairings went the other way: 72 with memory and 82 without. Memory stays
on, because it never clearly hurt and should help more after several games.

Choosing its own team for this opponent as well won 113.5 of 200, no more than memory alone. The
first test had looked better (91 of 150).

Nobody has tested it after many games against the same person. The arena opponents
always bring the same team again, which people don't.

## Why it doesn't expect old choices again

The bot used to expect that an opponent repeats their choices. If they used Earthquake the last time these
two Pokémon met, some of its guesses allowed nothing but Earthquake. The more often the two had met, the more
guesses did that: 1 in 6 after one meeting, 2 in 3 after ten.

That sounds sensible, but it made the bot weaker ([experiment](experiments/2026-12-25-old-choices.md)). A choice
depends on much more than the two names: how much HP is left, what the opponent knows by now, who else is still
alive. An old choice also hides the danger of all the others.

`--habits yes` turns it back on. The bot still remembers sets and leads. For predicting choices there is a better
way that looks at the whole position: [predicting-opponents.md](predicting-opponents.md).

## Learning from its own leads

At team preview the search finds most of our leads about equally good, so it used to send out the same one every time,
also after losing with it. Now the bot looks at its earlier games against this player with the same teams, or almost:

- **Our lead:** it compares how those games ended with the win chance it had promised. A lead that did worse loses a few
  points, and another one gets a try. One game counts little, because it is mostly luck.
- **Their lead:** many people choose it after seeing our team. So a game in which we had another team counts only a third.

This works from one ladder game to the next, without a new version ([experiment](experiments/2026-12-26-regulars.md)). It
can find a better lead, but it can't rescue a team that is simply bad against theirs.

## Being harder to learn

- It chooses its team for each opponent. In about a second it plays quick practice battles between
  each of its own teams and the ones this player used before. A team that does well is more likely,
  and a team this player saw lately is less likely.
- On the ladder the opponent is unknown until the battle starts, so there it only avoids its own latest teams.
- It builds new teams every time it starts.

## Options

| Option | Meaning | Default |
| --- | --- | --- |
| `--logs DIR` | where games are saved | `logs/games`, or `logs/ladder` |
| `--memory DIR` | folder to remember from, or `off` | `logs` |
| `--habits yes` | expect opponents to repeat what they did in earlier games | off |
| `--lead-results no` | don't avoid leads that did worse than expected | on |
| `--lead-teams no` | expect the same lead whichever team we bring | on |
| `--known-teams off` | don't recognize published teams | on |

The arena keeps the memory off unless you ask for it. Most of its teams are published, so the
bot would look stronger than it is.

The code is in `src/opponent_memory.cpp` (remembering and comparing teams), `BattleView::withRecall`
and `BattleView::expected` in `src/battle_view.cpp` (using it), and `TeamPicker` in `src/main.cpp`.
