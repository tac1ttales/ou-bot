# How the bot remembers opponents

A strong player gets better against you with every game, because they learn your teams. This is
how ou-bot does the same, and how it avoids being learned.

## What it remembers

`accept`, `challenge` and `ladder` save every game in the `logs` folder and read that folder when
they start. For each player the bot then knows:

- **their teams:** the six Pokémon, and every move, item, ability and Tera type they showed
- **their leads:** which Pokémon they sent out first
- **how they act:** what they did when the same two Pokémon faced each other before, and how
  often they switch at all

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

We played the same 150 pairings of teams four times: search bot against itself, 0.1 s per choice.

| What the bot had | Won |
| --- | --- |
| no memory | 82 of 150 (55%) |
| the opponent's team recognized as somebody else's | 76 of 150 (51%) |
| one earlier game against this opponent | 72 of 150 (48%) |
| the same, and choosing its own team for this opponent | 91 of 150 (61%) |

With 150 games each number can be off by about 8 points either way. So remembering sets after a
single game shows no gain yet. Choosing the team for the opponent looks useful: about 9 points
better than the average of the two runs without it, but that could still be anything from -1 to 19.
Nobody has tested it after many games against the same person. The arena opponents
always bring the same team again, which people don't.

Predicting moves is harder than predicting sets. When the same two Pokémon met again, the
opponent (our own bot) did the same thing about half the time, so one earlier game only counts as
a weak hint.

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
| `--known-teams off` | don't recognize published teams | on |

The arena keeps the memory off unless you ask for it. Most of its teams are published, so the
bot would look stronger than it is.

The code is in `src/opponent_memory.cpp` (remembering and comparing teams), `BattleView::withRecall`
and `BattleView::expected` in `src/battle_view.cpp` (using it), and `TeamPicker` in `src/main.cpp`.
