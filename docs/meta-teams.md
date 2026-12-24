# Building teams around the metagame

"The metagame" is what people are playing right now. `metatool` reads it from
Smogon's monthly ladder statistics and builds teams for it, in two styles:

- **strong**: popular Pokémon that are proven to work together
- **wacky**: at least three Pokémon that are on fewer than 2% of teams, chosen
  because they still do well against what everybody else brings

## The bot builds its own team

You don't have to do anything: when `oubot` starts, it builds six teams and picks one of them for
each battle. They differ every time.

It relies on strong teams. It also builds its best wacky team and gives it one chance: that team and
every strong one play 400 new practice battles each. The wacky team joins only if it wins clearly
more often than the best strong team, by more than luck explains (two standard errors, about 7
points). Then it replaces the weakest strong team. This should be rare.

```
./build/oubot accept                                # strong teams, and a wacky one if it is exceptional
./build/oubot accept --style wacky                  # only wacky; or: strong, mix (half and half)
./build/oubot arena --vs-team build --games 10      # the opponent builds too
./build/oubot arena --team teams/smogon             # don't build, use a folder of teams
```

It first shows what it built, and saves the teams in `teams/built/`, where the next build with
the same star replaces them. To play with the same teams again, use `--team teams/built/gen9ou`,
or give `--seed` a number to build the same teams again.

## The separate tool

`metatool` does the same with more settings, and shows what is popular.


```
./build/metatool report                                  # what is popular, rising and falling
./build/metatool build --style strong --count 3 --out teams/meta/gen9ou/strong
./build/metatool build --style wacky --seed 2            # another seed gives other teams
./build/oubot arena --vs search --team teams/meta/gen9ou/wacky   # play with them
```

A build takes one to two minutes. Add `--format gen9championsou` for Champions OU.
The files are in Showdown's export format, so you can also paste one into
Showdown's own teambuilder and play it yourself.

## Get new statistics

Smogon publishes a month's statistics in the first days of the next month.
Update your Showdown folder first (`git pull`, then `node build`), because its
rules say what is banned today:

```
node scripts/update_meta.js ../pokemon-showdown gen9ou
node scripts/update_meta.js ../pokemon-showdown gen9championsou
node scripts/validate_teams.js ../pokemon-showdown gen9ou teams/meta/gen9ou/*/*.txt
```

The ban check matters. Roaring Moon was on 25% of teams in November 2026 and
has been banned since, so the tool leaves it out.

## Tournaments and top players

`scripts/update_tournaments.js` adds a second source: what strong players bring when it counts.

```
node scripts/update_tournaments.js ../pokemon-showdown gen9ou        # the last 90 days
node scripts/update_tournaments.js ../pokemon-showdown gen9ou 30     # or the last 30
./build/metatool report                                              # now has a "tourn." column
./build/metatool samples --out teams/samples                         # all collected teams as files
```

It starts from the battles, team links and forum threads in `data/meta/tournaments.json`, which come
from Smogon Champions League VI. Everyone who played there counts as a strong player, and so do the
people they met in other tournaments. The script looks up the public replays of up to 120 of them
and keeps the newest 500 battles that were played on Smogon's tournament server or rated 1800 and
higher on the ladder. To follow another tournament, add links to that file.

What the builder does with it:

- **Which Pokémon to prepare for:** ladder and tournament usage each count for half, once at least
  100 tournament teams are known.
- **Which sets to use:** sets from teams that players published whole are added to the choices.
- **Who to practise against:** tournament teams join Smogon's sample teams.

**Certain or guessed?** A replay always shows all six Pokémon, but only the moves, items and
abilities that were used. `scripts/replay_teams.js` fills the rest with the known set that fits best
and lists it under `guessed` in `tournament.json`. EVs and natures are always guesses. We checked
the reader on 400 of our own battles, where the real teams are known: all 13,282 moves, items,
abilities and Tera types it read were right. Of its guesses, 72% of the moves and 67% of the items
were right. Expect less for real players, because those test teams used sets that it knows.

## How a team is made

1. **Duels.** Every known set fights each of the 40 most used Pokémon one
   against one, using the bot's own simulator and search. Where the ladder
   statistics show how such a meeting usually ends, that is mixed in.
2. **A star and five partners.** Each draft starts from one Pokémon and five
   random partners.
3. **Swapping.** The builder tries every set in every slot, keeps the swap that
   raises the score most, and repeats until nothing helps. This is called hill
   climbing. The score adds up answers to common Pokémon, basic jobs (Stealth
   Rock, hazard removal, speed, both kinds of attacker) and shared weaknesses.
   Strong teams also get points for popular picks and common partners.
4. **A knockout tournament.** 32 drafts (48 when `oubot` builds its own teams) play practice battles inside the
   simulator against Smogon's sample teams and the tournament teams. Each round drops the worse half and
   doubles the battles for the rest.

## Files, in reading order

| File | What it does |
| --- | --- |
| `scripts/update_meta.js` | downloads statistics, sets and sample teams, and drops what is banned |
| `scripts/replay_teams.js` | reads both teams from the log of a battle, and marks what is a guess |
| `scripts/update_tournaments.js` | finds and downloads tournament battles and published teams |
| `include/meta.h`, `src/meta.cpp` | loads that data; settles "Leftovers or Rocky Helmet" by what is most common |
| `include/teambuilder.h`, `src/teambuilder.cpp` | the four steps above; the numbers to play with are at the top |
| `src/own_teams.cpp` | what `oubot` runs when it starts: a shorter version of the four steps, then the test for the wacky team |
| `src/meta_main.cpp` | the command line of `metatool` |
| `tests/test_meta.cpp` | checks the rules every team must follow |
| `scripts/validate_teams.js` | asks Showdown whether team files are legal |

## Results

Measured on 24 December 2026 on a local Showdown server. Our bot played both
sides with 0.1 seconds per move, so only the teams differ. No choice was
refused and no battle failed. The range in brackets is where the true win rate
probably lies (95%).

| Gen 9 OU teams | against Smogon's sample teams | against random sets |
| --- | --- | --- |
| strong | 230 of 400 won, 57.5% (53-62%) | 106 of 150, 71% (63-77%) |
| wacky | 226 of 400 won, 56.5% (52-61%) | 110 of 150, 73% (66-80%) |
| the bot's earlier three teams | 86 of 200 won and 1 tie, 43% (37-50%) | not measured |
| Smogon's sample teams | 113 of 200 won, 56.5% (50-63%); 50% expected | 99 of 150 and 1 tie, 66% (58-73%) |

The builder practises against those same sample teams, so the first column
flatters it. The second column uses opponents it never saw. There, both styles
are a little ahead of the sample teams, but the ranges overlap.

In half of the 400 battles our teams sat on the challenging side and in half on
the other, because the sample teams won 56.5% against themselves from the
challenging side. That could be luck or a small advantage of that seat.

Champions OU, against the sample teams: strong won 48 of 100 (38-58%), wacky 55
of 100 (45-64%). That is about even. There are fewer written sets (182) and
only 7 sample teams to practise against.

The teams that `oubot` builds when it starts get a shorter tournament. A mix of strong and wacky
ones won 117 of 200 battles against Smogon's sample teams, 58.5% (52-65%), with 0.1 seconds per
move and each side challenging half the time. The same caveat applies: those are the teams it
practised against.

**Does the tournament data make better teams?** Not measurably, so far. We built teams with and
without it, using only battles from before December, and played both against 129 tournament teams
from December, 200 battles per row (24 December 2026, 0.1 seconds per move):

| Teams | without tournament data | with it |
| --- | --- | --- |
| strong | 141 of 200 won, 70.5% (64-76%) | 135 won, 67.5% (61-74%) |
| wacky | 125 won, 62.5% (56-69%) | 119 won, 59.5% (53-66%) |

The differences are within luck. These win rates say little about the players: our bot played
their teams, mostly with guessed sets.

**Strong or wacky?** With hidden sets on the server, strong teams beat the old mix 293 to 207. They won
65% against its wacky teams and 52% against its strong ones. In five builds, the best wacky team was
4 to 13 points behind the best strong team, so none joined
([details](experiments/2026-12-24-strong-teams.md)).

## What we learned

- **Building beats guessing.** Before the tournament, 24 strong drafts won 53%
  of their practice battles and 24 random teams of popular Pokémon won 43%. For
  wacky teams it was 43% against 30%.
- **A trend does not continue.** We tried predicting next month's usage by
  extending the last change. Over 14 months of data that was worse than assuming
  nothing changes, so trends are shown in the report but not used for building.
- **Duels alone are a weak signal.** Their results barely follow the ladder's
  own numbers (correlation 0.13), so practice battles make the final choice.

## Known limits

- Statistics are up to five weeks old by the time the next ones appear.
- The bot plays both sides in every test. A team that suits our bot may not
  suit a person, or hold up against people.
- Practice battles let both sides see everything, which real battles do not.
- The builder likes Choice items and strong attackers, and undervalues slow,
  defensive teams that win over many turns.
- Popular Pokémon without a written set get their most common moves and item.

## Credits

Statistics, sets and sample teams: [pkmn/smogon](https://github.com/pkmn/smogon)
(MIT licence), from Smogon's published data. Each sample team's author is in
`data/meta/<format>/teams.json`.
