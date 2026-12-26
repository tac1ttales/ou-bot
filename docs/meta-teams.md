# Building teams around the metagame

"The metagame" is what people are playing right now. `metatool` reads it from
recent battles, tournaments and Smogon's statistics, and builds teams for it, in two styles:

- **strong**: popular Pokémon that are proven to work together
- **wacky**: at least three Pokémon that are on fewer than 2% of teams, chosen
  because they still do well against what everybody else brings

## The bot builds its own team

You don't have to do anything: when `oubot` starts, it builds six teams and picks one of them for
each battle. They differ every time.

For each team it also shows the playstyle, and which playstyles that team does best and worst against.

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

## Teams that get better: the pool

Building starts from zero every time. The pool does not: it keeps the bot's own teams and improves
them for as long as you let it.

```
./build/oubot grow                       # until you press Ctrl+C; it saves after every round
./build/oubot grow --rounds 10 --cores 4
```

The teams are in `teams/pool/gen9ou`. The best of them become [master teams](masters.md), which
the bot plays with. Without master teams it plays with this folder, and doesn't need to build anything when it starts. Use `--team build` to get fresh ones anyway.

A new pool starts with a knockout between 48 built teams and the ones that good players published.
The best eight stay. Then every round has four steps:

1. **Change.** Copy a team and swap one set or one Pokémon. Sometimes the new set is made up. Half of the
   new Pokémon are ideas from other good teams. A quarter of the entrants are completely new teams.
2. **Practice.** 16 changed teams play the same opponents as the teams they come from. The worse half
   drops out, the rest plays twice as many battles, and so on.
3. **Exam.** The best one plays 1,000 new battles, and so does the team whose place it wants. The opponents
   are teams that are never used for practice. It must win more often by two standard errors, about
   4 points. Otherwise nothing changes.
4. **Clean up.** A team 8 points behind the best one leaves. Its file moves to `retired/`.

**Original teams.** Small changes to a good team rarely lead to a really new idea, because the first
steps away from it lose games. So every fourth round invents instead (`--invent yes` makes that every
round):

1. Start 32 teams around rare Pokémon that do well in the duels.
2. Let them practice. The best eight stay and get changed copies, also with sets that nobody wrote down:
   another item, move or Tera type that a few players do use.
3. Repeat for six generations. The originals only compete with each other here.
4. The best one takes the same exam as every other team. It gets no bonus for being original.

"Original" means that it shares at most three Pokémon with every one of the roughly 800 teams that we
know from tournaments and Smogon's samples, and with every team in the pool. So once an idea has joined
the pool, the next search looks for another one. The best eight stay in `teams/pool/gen9ou/ideas`, and
the next search goes on from there.

**Real games count too**, on the ladder or against people. If both ratings are known, they say how
often a team should win. Otherwise it is compared with the whole pool. Few games say little: four
unexpected wins in four games add only 2 points, and it takes 100 games before half of the
difference counts.

**Isn't a fixed pool easier to predict?** It would be with one team. So:

- Two teams share at most three Pokémon, and no Pokémon is on more than four teams.
- The bot rotates. The half of its teams that was shown last has to wait, so with six teams nobody sees
  one again before three others. It also remembers what each opponent has seen.
- Every team can have three more versions: the same six Pokémon with another set for one of them. Every fourth round
  of `grow` looks for some, and `--versions yes` does only that. They must do about as well as the usual version in
  the exam. The bot switches between them. Those are the files that end in `_b`, `_c` and `_d`.
- `grow` keeps changing the teams, and the metagame changes them too: after new statistics, every
  team takes a new exam.

**Why hidden sets?** The builder's own practice battles let both sides see everything. We compared 60
teams, each with 240 practice battles, against how the same teams did in 3,100 battles on the server.
Practice with open teams did not predict those results at all. Practice where both sides guess the hidden
sets did, though weakly. So the pool only uses the second kind.

## Do the six fit together?

Winning practice battles is not enough. One team in the pool had Pelipper, which brings rain, but only
Pelipper itself and Zapdos got anything out of it. It still won its exam, because the other five were strong.
A better sixth Pokémon would have done more. So now a team must also follow these rules:

| Rule | Example |
| --- | --- |
| Whoever brings sun, rain or snow needs at least two partners that live from it | Pelipper with Barraskewda and Ogerpon-Wellspring |
| Whoever needs a weather or terrain needs a partner that brings it | Swift Swim, Aurora Veil, Grassy Glide |
| Two Pokémon never bring different weathers | |
| In Champions, a Pokémon with its Mega Stone counts as the Mega. It may bring weather just for its own attacks | Mega Charizard Y |
| Trick Room needs three slow Pokémon | |
| Reflect, Light Screen and Aurora Veil need two partners that raise their own stats behind them | Dragonite with Dragon Dance |
| Sticky Web needs four attackers that profit from slower opponents | |
| Somebody sets entry hazards | Stealth Rock |
| When a teammate loses a quarter or more to Stealth Rock, somebody removes it | Rapid Spin, unless it wears Heavy-Duty Boots |
| Never three Pokémon weak to the same type when nobody resists it, or five when only one does | |

The rules hold for every team that the bot builds, changes or invents. `oubot grow` first retires teams
that break one. `src/synergy.cpp` has the rules, with the numbers to play with at the top.

**Are these the right rules?** We checked them against 914 teams of good players, and 73% break none. The
hazard rules are the strictest: 12% of those teams set no hazards, and 9% fear Stealth Rock without
removing it. All 7 weather teams that fail, out of 70 with sun or rain, come from replays, where we had to
guess the hidden sets. Rules that good players break more often, such as "only one Pokémon removes hazards", were
dropped. A team can follow every rule and still be mediocre. The practice and the exam decide that.

Do you want a team of one playstyle? This searches for the best rain team and lets it take the exam:

```
./build/oubot grow --playstyle rain --rounds 1
```

## Playstyles

Players sort teams by how they want to win. The bot does too:

| Style | How the bot recognizes it |
| --- | --- |
| sun, rain, snow | somebody brings that weather when entering the battle, such as Pelipper with Drizzle |
| sand | the same, and somebody profits from it, such as Excadrill with Sand Rush. Tyranitar alone is not a sand team |
| Trick Room | two or more Pokémon know Trick Room |
| hyper offense | at most one sturdy Pokémon |
| bulky offense | two sturdy Pokémon |
| balance | three or four |
| stall | five or six |

"Sturdy" means that a Pokémon puts more training (EVs) into HP and defenses than into attacking and
speed.

At team preview the sets are hidden. `StyleReader` then goes by how people usually play each
Pokémon and gives a chance for every style. We checked it on 47 teams whose real sets are known. Its most
likely style was the right one for 31. For most of the others it was one step away, such as bulky
offense instead of balance. With the real sets, all sample teams whose names end in "HO", "BO", "Sun"
or "Sand" come out as their authors call them.

```
./build/metatool styles                                      # what was measured last time
./build/metatool styles --replays build/replays/gen9ou       # measure again
./build/metatool tera --replays build/replays/gen9ou         # which Tera types people really use, see tera.md
```

This is what 23,330 public battles from 14 November to 24 December 2026 say:

| Style | Everyone | Strong players | Extra wins in 100 battles | Luck alone |
| --- | --- | --- | --- | --- |
| bulky offense | 25.3% | 31.8% | -0.5 | 0.8 |
| balance | 29.2% | 27.0% | -1.4 | 0.8 |
| hyper offense | 24.7% | 24.1% | +1.6 | 0.8 |
| stall | 5.3% | 10.1% | -5.2 | 1.7 |
| sun | 6.2% | 3.8% | +0.7 | 1.4 |
| snow | 3.9% | 0.9% | +2.9 | 1.8 |
| rain | 3.4% | 0.8% | +1.9 | 1.7 |
| sand | 2.0% | 1.4% | +3.4 | 2.4 |

- **Strong players** are rated 1700 or higher, or played in a tournament.
- **Extra wins** are compared with what the two ratings predict. Without that, a style that good
  players like would look strong by itself.
- **Luck alone** is how far that number usually moves by chance. Only stall's is clearly more than
  luck. It loses most to hyper offense.
- **One player counts for at most 5 battles per style.** At first snow looked very strong (+8.9 in the
  newest 30 days), but a third of its battles came from four people.
- These are battles that somebody saved, so they are not a perfect sample of the ladder.

The builder uses the numbers twice. Every style gets at least three drafts, and the common and
winning ones get more. The practice battles meet each style as often as people bring it. The more a style is
expected, the more it counts, so a team that only beats rare styles drops out.

`bash scripts/weekly.sh` refreshes all of this. For Champions OU, use `bash scripts/weekly.sh gen9championsou`.
It has few strong teams to count, so there "strong" stays close to everyone.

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

## Themes

A playstyle says how a team wants to win. A theme is an idea it is built around, and a team can have several:
balance with Regenerator and pivots, for example. `include/themes.h` lists them, and `src/themes.cpp` has the numbers.

| Theme (`--theme`) | A team has it with | Share of good teams |
| --- | --- | --- |
| `hazardstack` | two kinds of hazards: Stealth Rock, Spikes, Toxic Spikes | 42% |
| `futuresight` | Future Sight | 15% |
| `setup` | four Pokémon that raise their own stats | 12% |
| `trapping` | a move or ability that stops switching, such as Magnet Pull | 8% |
| `fatcore` | four Pokémon that heal themselves with a move | 7% |
| `regenerator` | two Pokémon with Regenerator, which heals a third of their HP when they leave | 6% |
| `stickyweb` | Sticky Web | 6% |
| `boots` | four pairs of Heavy-Duty Boots | 5% |
| `wishregenerator` | Wish, and another Pokémon with Regenerator | 5% |
| `grassyterrain` | Grassy Terrain | 3.5% |
| `pivots` | four Pokémon with U-turn, Volt Switch or a similar move | 3.5% |
| `hex` | Hex or a similar attack, and two Pokémon that spread status | 3.4% |
| `screens` | Reflect and Light Screen | 3.3% |
| `knockoff` | three Pokémon with Knock Off | 2.2% |
| `auroraveil` | snow and Aurora Veil | 2% |
| `paralysis` | two Pokémon that paralyze | 1.7% |
| `toxic` | two Pokémon with Toxic | 1.2% |
| `sametype`, `electricterrain`, `psychicterrain`, `mistyterrain`, `tailwind` | three attackers of one type, or the terrain or move | under 1% each |

"Good teams" are the ones in 15,501 saved battles whose player was rated 1500 or higher or played in a
tournament. We had to guess the sets they didn't show, so the shares are rough.

This looks for the best team with a theme and saves the best two in `ideas/`:

```
./build/oubot grow --theme regenerator --rounds 1
```

With `--invent yes`, the team must also be original: at most three Pokémon shared with any team we know.

It starts with teams of good players that have the theme and with built teams. In those, it swaps one
Pokémon at a time for one that brings the theme closer. The rest works as for original teams: six generations of
practice and changed copies, then the exam.

## The strongest team for the ladder

The pool grows slowly and all its teams must stay different. This command only asks: which six win most against what we really meet?

```
bash scripts/find_strongest.sh           # two to three hours on four cores
```

1. **The opponents.** `data/meta/gen9ou/faced.json` holds the teams that the bot met on the public ladder in the last
   60 days, from players rated at least 1400. `scripts/update_faced.js` makes it out of our own game logs. In practice, 60% of the
   opponents are teams from the ladder. A team we met often comes up more often.
2. **The search.** Our master teams, teams of good players and new ones start together. The best get changed copies, and that
   repeats for eight generations. A quarter of all opponents never take part. They are kept for the exam.
3. **The exam.** The best few, which must differ from each other, and the masters play those kept opponents. The bot thinks longer here.
4. **The server.** The best three play next to the masters on a local Showdown server. The winner plays again in new
   games, 600 of them, and only those count. It must win clearly more often than the masters do on average, by two standard errors.

You can stop it with Ctrl+C. The same command goes on later with the part that wasn't finished.

Why play again? If you test ten equal teams, one of them looks best by luck. New games show what remains. That is no theory: the
first team it found won 77% of its first match and 59% of the next one.

**One type of team.** `--playstyle hyperoffense` or `--theme NAME` only looks for teams of that kind. `--against teams/stall`
adds stall teams to the opponents, 30% of all, and `--without zamazenta` leaves out a Pokémon that we use enough already:

```
bash scripts/find_strongest.sh gen9ou 200 4 --playstyle hyperoffense --against teams/stall --without zamazenta
```

A team that passes is saved in `teams/strongest/gen9ou`. The bot doesn't play it until it is a [master team](masters.md).
Results: [experiment](experiments/2026-12-26-strongest-teams.md).

## When one Pokémon keeps losing

Sometimes a team is fine except for one Pokémon, or that Pokémon's set. This looks for something better in its place:

```
build/oubot grow --fix data/masters/gen9ou/teams/cinderace_3.txt --slot tinglu --save build/fixes
```

It tries 12 other sets and 12 other Pokémon, and all of them must fit the team. They play practice battles, and after each round the weaker half is dropped. The last three play new battles next to the old team. The new teams are saved in `build/fixes`, best first, and `fixes.txt` lists how often each of them won.

Nothing in use changes. The simulator can't judge small differences, so play a match on a local server before you use a new team.

Does the team have a weak spot, such as stall? Then `--against teams/stall --against-share 40` puts stall teams among the opponents, 40% of them.

## Staying up to date

The metagame moves within weeks, and Smogon publishes its statistics only once a month. So the bot looks at
five sources, and the freshest ones count most:

| Source | How fresh | What the bot uses it for |
| --- | --- | --- |
| Saved ladder battles of players rated 1500 or higher | the last days; a battle from a week ago counts half, from two weeks ago a quarter | which Pokémon to prepare for |
| Teams that the bot met on the ladder itself, from opponents rated 1400 or higher (`scripts/update_faced.js`) | the last 60 days | opponents to practice against: a team we meet often comes up to three times as often |
| Teams of players rated 1600 or higher | the last 14 days | opponents to practice against, and teams to recognize |
| Tournament teams | the last 90 days, the newest come first in practice | the same |
| Smogon's statistics and sample teams | last month; the sample teams change every week or two | details such as items and moves, sets to build with |

Three of five practice opponents come from the ladder (the second and third row), because that is where we play.
A log shows only a part of each set. So `update_faced.js` puts together what every game against the same
team showed, and fills in the rest with what people usually use.

**Is fresher really better?** We checked it with 40 days of battles. For three different weeks we guessed what
players rated 1500 or higher would bring, using only what was known before that week. The error is
how much of six Pokémon we got wrong, in points out of 100. Lower is better.

| Guess from | Error |
| --- | --- |
| last month's statistics | 15.1 |
| one week of battles that is two weeks old | 15.7 |
| the last 7 days | 13.1 |
| all battles, where a week ago counts half (**what the bot does**) | 12.2 |

So a week that is two weeks old is no better than the monthly numbers. A part of every error is luck, because
those weeks only had 700 to 2,700 teams each. Tournament usage changes more slowly: there, 90 days
predicted the next two weeks as well as shorter windows did, so all 90 days count.

### How it updates

When the bot starts to play in public and its data is a week old, it starts the update by itself. That
runs in the background, takes a few minutes to a quarter of an hour, and counts from the next start on. `--refresh no` turns this off.
What it did is in `build/weekly.log`. You can also do it by hand:

```
bash scripts/weekly.sh gen9ou --data-only     # only the data
bash scripts/weekly.sh                        # the data, then learning and new teams: takes hours
./build/metatool report                       # "now" is the last days, "month" is last month
```

The script keeps its own copy of Showdown in `build/showdown`, straight from Showdown's makers. The version from
`docs/local-server.md` does not change, so it would not know about new bans.

### What exists and what is allowed

The bot keeps these two apart, because they change for different reasons:

| Question | File | Changes when |
| --- | --- | --- |
| What does this Pokémon, move or item do? | `data/gen9/*.json` | the game or Showdown's copy of it changes |
| May it be used in this format today? | `data/meta/<format>/legal.json` | Smogon bans something, or allows it again |

Every update runs `scripts/update_rules.js`, which writes both again from the newest Showdown and compares them with
the old ones. It prints what is new, and adds it to `data/meta/<format>/changes.txt`. The new files only replace
the old ones when nothing big is missing and the bot can start with them.

What the bot does with each kind of change:

- **Banned:** see below.
- **Allowed again:** last month's statistics know nothing about it. So the bot takes its sets and usual moves from
  Ubers, the tier it comes from, until enough battles have shown how people use it here.
- **Changed stats, power and so on:** the simulator uses the new numbers from the next start on.
- **A new Pokémon:** the bot knows its types, stats, abilities and moves right away. It builds with it once there are published sets.
- **A new move, item or ability with an effect of its own:** the simulator has to learn that effect in C++. The update only
  tells you about it.

### Bans

When Smogon bans a Pokémon, item or move, this happens:

1. **At once.** Showdown refuses a team with something banned on it. The bot plays on with its other teams, and
   starts an update right away. When no master team is left, it plays the pool.
2. **At the update.** `scripts/drop_banned.js` asks Showdown about every team of the pool and every master team. The
   illegal ones move to `retired/` or `former/`. Banned Pokémon, items and moves also leave the data that new
   teams are built from.
3. **New teams.** `oubot grow` fills the empty places. With fewer than six teams left, it starts a new
   knockout between 48 built teams and the published ones, instead of adding one team per round.

`scripts/weekly.sh` does all of this. Then the new teams must prove themselves: `scripts/try_new_teams.sh` changes only a
copy of the pool, lets the copy play 1,000 battles against the old pool on a local server, and keeps it
only if it wins at least half.

[This experiment](experiments/2026-12-25-pretend-ban.md) bans a Pokémon that half of our teams had.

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

- **Which Pokémon to prepare for:** usage on the ladder in the last days and tournament usage each count for half, once at least
  100 tournament teams are known.
- **Which sets to use:** sets from teams that players published whole are added to the choices.
- **Who to practise against:** tournament teams join Smogon's sample teams and the recent ladder teams.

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
2. **A playstyle, a star and partners.** Each strong draft aims for a playstyle. It starts from one
   Pokémon, the star, and random partners. Weather teams also start with the Pokémon that brings the
   weather, and prefer the partners people put next to it.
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
| `scripts/update_rules.js` | brings the game data and the list of bans up to date, and says what changed |
| `include/legal.h`, `src/legal.cpp` | reads the list of bans, so that no banned set gets into our teams or our guesses |
| `include/themes.h`, `src/themes.cpp` | the themes a team can be built around |
| `scripts/update_meta.js` | downloads statistics, sets and sample teams, and drops what is banned |
| `scripts/replay_teams.js` | reads both teams from the log of a battle, and marks what is a guess |
| `scripts/update_tournaments.js` | finds and downloads tournament battles and published teams |
| `include/meta.h`, `src/meta.cpp` | loads that data; settles "Leftovers or Rocky Helmet" by what is most common |
| `include/playstyle.h`, `src/playstyle.cpp` | names the playstyle of a team, with known or hidden sets |
| `include/style_stats.h`, `src/style_stats.cpp` | counts playstyles in saved battles, and which of them win |
| `include/teambuilder.h`, `src/teambuilder.cpp` | the four steps above; the numbers to play with are at the top |
| `include/synergy.h`, `src/synergy.cpp` | the rules for six Pokémon that fit together |
| `include/team_pool.h`, `src/team_pool.cpp` | the pool that `oubot grow` improves |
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

**Do playstyles help?** Probably a little. Teams from the builder that knows about them won 538 of 1,000
against the teams from the version before ([details](experiments/2026-12-24-playstyles.md)).

**Is the pool better than building from zero?** Yes, on average: its teams won 557 of 1,000 against 30
freshly built ones ([details](experiments/2026-12-24-team-pool.md)).

**Can it invent strong teams?** Yes, two so far. Together they won 550 of 1,000 against the same 30 built teams
([details](experiments/2026-12-24-original-teams.md)). One is in the pool: `zamazenta`. The other
is `ideas/idea_1.txt`. The simulator's exam wanted it in place of `greattusk_3`, but that team did better on
the server (64%), so it stayed.

**Do teams that fit together win more?** No, about as much: 495 of 1,000 against the pool from before
([details](experiments/2026-12-25-teamwork.md)).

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
