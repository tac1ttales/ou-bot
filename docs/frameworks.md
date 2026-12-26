# Reading the plan of the whole team

You see Araquanid at team preview, next to Gholdengo and Glimmora. You already know a lot: this is
probably a Sticky Web team. Araquanid will set the web and may then faint. So it doesn't carry Leftovers for a long game. It
carries something for that one job, such as a Custap Berry or a Red Card.

A plan like this is called a **framework**. The bot recognizes frameworks and uses them to guess
hidden items, moves and Tera types.

## The frameworks it knows

Every team has one **playstyle**: sun, rain, sand, snow, Trick Room, hyper offense, bulky offense, balance or
stall. [How the bot tells them apart](meta-teams.md#playstyles).

On top of that, a team can have one or more **plans**:

| Plan | Recognized by |
| --- | --- |
| Sticky Web, Aurora Veil, Wish, Future Sight, Tailwind | that move |
| Reflect and Light Screen | one of those two moves |
| Spikes | Spikes, Toxic Spikes, Ceaseless Edge, or the ability Toxic Debris |
| hazard stack | two of Stealth Rock, Spikes and Toxic Spikes |
| Regenerator | two Pokémon with that ability |
| Wish and Regenerator | Wish, and two Pokémon with Regenerator (the one with Wish may be one of them) |
| paralysis | two Pokémon with a move such as Thunder Wave or Nuzzle |
| Toxic | two Pokémon with it |
| Hex and status | Hex or a similar move, and two that spread burns, poison or paralysis |
| Heavy-Duty Boots | four Pokémon that hold them |
| fat core | four Pokémon that heal themselves with a move |
| Electric, Grassy, Misty and Psychic Terrain | an ability such as Rillaboom's Grassy Surge, or the move |
| pivots | four with U-turn, Volt Switch, Flip Turn, Parting Shot, Teleport or Chilly Reception |
| Knock Off | three with it |
| setup | four that raise their own stats |
| trapping | Magnet Pull, Arena Trap, Shadow Tag, or a move such as Whirlpool |
| Baton Pass or Shed Tail | one of those two moves |

[Team styles](team-styles.md) explains how the bot plays with and against them.

## Step by step

1. **At team preview** the bot only sees six names. It knows how often each Pokémon has each move. Araquanid has Sticky Web 99%
   of the time, so this is a web team with 99% certainty.
2. **The habits.** It looks up what each Pokémon usually changes on such a team, and next to these five teammates.
3. **The guesses.** The search imagines complete enemy teams. Each choice now comes up more or less often than usual.
4. **Every turn again.** Before each decision the bot starts over with everything the battle has shown. If Araquanid turns out to
   have four other moves, the web plan drops to 0%, and all six guesses change with it. A revealed move
   also says something about its own Pokémon: Araquanid with Endure has a Custap Berry more often, because Endure
   leaves it at 1 HP and the berry then lets it move first.

You can read along: the bot's notes for each turn contain a line such as
`Their team: hyper offense 72%, Sticky Web 99%`.

## Where the habits come from

Nobody typed them in. `metatool` counted them in 23,472 public battles between people. A player who uses the same six
Pokémon all day counts as one team, which leaves about 19,000 teams.

The bot stores a **lift** for each pair of a fact and a choice: how much more often the choice is made when the
fact is true. Lift 2 means twice as often, lift 0.5 half as often. The usual chance times the lift gives the new one.

With few examples, a big lift may be luck. So 40 imaginary average sets are mixed in. After 40 real
sets, the bot believes half of the difference, and after 400 almost all of it.

Facts also overlap. Pelipper and Barraskewda both say "rain". Counting both fully would be
like hearing the same rumor twice and believing it more. So every lift counts for about half (`mates`, `own` and `frameworks` in
`include/frameworks.h`).

## See what it learned

```
./build/metatool frameworks             # the clearest differences for each framework
./build/metatool frameworks --top 20    # more of them
```

Some lines from it, with the share on other teams first:

| Framework | Pokémon | Change |
| --- | --- | --- |
| sun | Raging Bolt | Weather Ball 12% to 51% |
| rain | Raging Bolt | Thunder 1% to 64%, because Thunder can't miss in rain |
| Trick Room | Cresselia | Lunar Dance 20% to 87%: it faints on purpose to bring in an attacker |
| stall | Corviknight | U-turn 74% to 30%, Protect 2% to 48% |
| Sticky Web | Gholdengo | Air Balloon 33% to 64% |
| hyper offense | Great Tusk | Booster Energy 20% to 44% |

These numbers are the ones from December 24, 2026. `bash scripts/weekly.sh` counts again with the newest battles. It
learns from the older ones first and checks on the newest fifth. The file only changes when frameworks make those guesses better.

## What it can't do

- **Know the exact chance of a rare idea.** Few people save battles, and a set that nobody has shown can't be learned.
- **Read EVs.** Battles between other people don't show them. [Damage clues](damage-clues.md) help there.
- **Notice an item that was never used.** People only show items that do something, so those are counted more often.
- **Champions OU.** There are no saved battles of it yet, so the bot guesses there as before.

## Switch

`--frameworks yes|no`, and `--vs-frameworks` for the opponent in the arena. The move advisor uses it too. It takes about 2
milliseconds per decision, which comes out of the thinking time.

The code: `src/frameworks.cpp` recognizes and gives hints, `src/framework_learner.cpp` counts and checks, and
`SetPredictor::drawFromLadder` uses the hints. Results: [experiment](experiments/2026-12-24-frameworks.md).
