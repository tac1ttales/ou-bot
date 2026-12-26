# Mastering a team

Good players know their own team inside out: which Pokémon must stay healthy, which opponent has to
go first, when a sacrifice is fine. `oubot master` gives ou-bot the same thing. It plays
thousands of quick battles with one team, against about 900 real teams, and learns what decides them.

## Use it

```
./build/oubot challenge --user NAME --team teams/mastered --mastery data/mastery/gen9ou
```

`teams/mastered` holds the teams it practiced, `data/mastery/gen9ou` what it learned about them. The bot
recognizes a practiced team by its six Pokémon. With any other team, `--mastery` changes nothing.

To practice with a team of your own, save it as a text file in Showdown's export format:

```
./build/oubot master --team my-team.txt --cores 10
```

Practice again when you change a set.

## What it learns

The bot judges a position with points ([training.md](training.md)). For most teams those are the same. For a
team it has practiced, it adds extra points:

| Lines in the file | What they can say |
| --- | --- |
| `mine kingambit 9.9 10.8` | our Kingambit is worth 9.9 points more than usual while it lives, and 10.8 more at full HP |
| `foe zamazenta 23.4 -3.3` | the same for one of theirs. A high number means: get rid of it |
| `ours stealth_rock 4.1` | Stealth Rock on our side hurts this team less than others |
| `theirs burned -6.0` | a burn on their side is worth more to us than usual |

A file can also hold what was learned about a whole playstyle, such as [stall](stall.md). It starts with
`style stall` instead of `team`, and helps every team of that style that has no file of its own.

The extra points come on top of the general weights, the long-term plan's included. When those improve,
the two still fit together. A neural network that judges positions replaces both ([design.md](design.md)).

## How it works

1. **Practice.** Our team plays random teams from the list in our own simulator. The opponent uses the
   general weights only. Every position and the winner are noted. As in a real battle, neither side sees
   the other's items, moves and spreads until they show: both guess. `--hidden no` turns that off.
2. **Study the losses.** In each lost battle it goes back to the three turning points and thinks 16 times
   longer about them ([lessons.md](lessons.md)).
3. **Learn.** The same method as in training looks for extra points that would have predicted all this
   better. They start at 0 and move only as far as the battles justify.
4. **Again.** The second round already plays with what the first one taught.

One battle in five is kept aside, to check that it learned something true and not just those battles
by heart.

## Which teams

We let 920 teams play a knockout in the simulator: three rounds, with fewer teams and longer thinking each
time. The four in `teams/mastered` were near the top of the last round and play differently from
each other, so that nobody can prepare for all of them.

## Does it work?

With the stall team it does: on the server it won 71% of 400 battles against teams it never met, and 60%
without practice. With the other
three we found no clear gain once sets are hidden, so it is off unless you ask for it. All results are in
[the experiment](experiments/2026-12-24-mastery-and-lessons.md).
