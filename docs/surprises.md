# When something doesn't go as expected

On December 25 the bot lost three games to the same Hatterene. It used Nuzzle 25 times. Nuzzle always
paralyzes, but nothing ever got paralyzed, because that Hatterene held a Covert Cloak. The bot never asked itself why.

Now it does what a person would do: notice, look for a reason, and change course in the same game.

## Notice

Every time somebody uses a move, `BattleView` takes a photo of the position just before it and one just after it.
The difference is an `Outcome`: who lost HP, new status, changed stats, a lost item. Together with the first photo that is an
`OutcomeClue` (`include/outcome_clues.h`).

## Look for reasons

Before each decision, `BattleView::studyClues` (`src/surprises.cpp`) works like this:

1. It draws 200 to 1,000 guesses at their complete set, as it did before for [damage](damage-clues.md).
2. For each guess it plays the same move 64 times in our own simulator. How often does it end like the real one did?
   With Leftovers, Nuzzle always paralyzes, so "no paralysis" has a chance of almost 0. With a Covert Cloak it has a chance of 1.
3. Guesses that fit everything so far stay. The others drop out.
4. If fewer than one guess in ten explains it, the bot also tries **every item in the game** and every ability that this Pokémon can have.
   So it finds a reason that nobody on the ladder uses. Together these ideas start with a chance of 2%.

The simulator knows the effects, so nothing here is written for one item. It works for Covert Cloak and also for Protective Pads,
Clear Amulet, Life Orb or Flash Fire.

**What doesn't happen also counts.** A hurt Pokémon that doesn't heal at the end of the turn has no Leftovers. One that attacks without
losing HP has no Life Orb. One that is still poisoned has no Lum Berry. `BattleView::quietItems` collects these.

## Abilities that stay silent

Some abilities never announce themselves. They only show in what doesn't happen, and the bot now listens for that:

| What happens | What the bot concludes |
| --- | --- |
| Poison or a burn takes no HP at the end of the turn | Magic Guard, if that Pokémon can have it |
| Poison takes no HP at full health | Poison Heal, if it can have it |
| Stealth Rock doesn't hurt a Pokémon that has no boots | Magic Guard |
| Poison, a burn, hazards or Life Orb hurt | Not Magic Guard |
| It comes back from the bench with a third more HP | Regenerator |
| It comes back with the same HP, or still poisoned | Not Regenerator, or not Natural Cure |

It draws no conclusion while Neutralizing Gas, Gastro Acid or a swapped ability is in play. The code is `quietAbilities` in `src/surprises.cpp`
and `switchIn` in `src/battle_view.cpp`.

## No reason? Change course anyway

If the opponent has a Zoroark, the Pokémon in front of us may be [Zoroark in disguise](disguise.md). Sometimes nothing explains it, because our simulator misses a rule. Then the bot goes by the result.
After one failure it expects the same failure in half of its worlds, after two in a row in two thirds, after three in three quarters. That move then
looks as bad as it is, and the search picks something else. Once the move works, the count starts again (`BattleView::oddMoves`).
The same goes for damage that is far from every guess.

## Going around in circles

Another game had 17 turns of Volt Switch into Landorus, which is immune, while Landorus used Earthquake into Zapdos, which is immune too.
The bot knew that nothing would happen. It just rated everything else about the same.

So the bot remembers every position, and what both sides did in it. If it has tried a choice twice in exactly the same position, another
choice that is about as good goes first (1% of win chance for each try, at most 5%). It also expects the opponent to
repeat themselves, in up to half of its worlds. There is one exception: when the opponent's useless move runs out of PP before ours, waiting is
worth something. That was the case in this game. Landorus used up its last Earthquake there, and playing the position out
200 times for each choice didn't show that switching was better.

## The other half of the Hatterene story

In the last of those games the bot said it would win 99% of the time while Hatterene kept using Calm Mind. That had another cause. One game earlier,
our Gholdengo had used Trick: it gave its Choice Scarf to Hatterene and got the Covert Cloak. The bot then saved "Hatterene holds a Choice Scarf"
in its [memory](memory.md). In the next game it believed that Hatterene was locked into Calm Mind.

Now it saves the item that a Pokémon **brought** (`BattleView::broughtBy`). After a Trick, that is the item we got. An item that never showed itself is saved too,
if what happened leaves less than 5% doubt. In older records, an item that our own team could have given away is ignored.

## In the log

`Surprise: our nuzzle into hatterene did something unexpected: probably item covertcloak (100%)`, or
`no reason found, so expect it again (2 in a row)`.

## Switch

`--surprises yes|no`, and `--vs-surprises` for the opponent in the arena. It takes 4 to 9 milliseconds per decision on average, which come out of the thinking time.

Results: [experiment](experiments/2026-12-25-surprises.md).
