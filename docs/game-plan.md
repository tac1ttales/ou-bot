# The game plan: thinking about the whole battle

The search looks a few turns ahead. That finds good trades and combinations, but not "keep Kingambit
healthy, because once Great Tusk is gone nothing they have can stop it". The game plan
(`include/game_plan.h`, `src/game_plan.cpp`) adds that view.

## What it does

**Before each search**, for each guess at the opponent's team, it compares every Pokémon of one side
with every Pokémon of the other: how much damage does the best move do per turn, who is faster, who
has a move that goes first, what does Leftovers give back? It does this before and after Terastallizing, for both. That is several
hundred damage calculations and takes about 0.03 milliseconds.

**In every position the search reaches**, it combines those numbers with the current HP, boosts and
status, and works out these things for each side:

| Weight | Question |
| --- | --- |
| `plan_duels` | How much HP do we keep in one-on-one fights, averaged over every pairing? |
| `plan_answers` | How much does our best answer to each of their Pokémon keep? |
| `plan_late_sweep` | How far would our best sweeper get against everything they have left, alone? It may use a boosting move first. Counts more as fewer Pokémon are left |
| `plan_active_duel` | Who wins if the two in battle now fight it out? |
| `plan_holds`, `plan_holds_easily` | Against how many of their Pokémon can one of ours stay in by healing? Only counts for [stall teams](stall.md) so far |

Both sides are described the same way, so the bot asks "what is *their* plan?" just as often as
"what is mine?".

This is why it changes decisions. Losing the only good answer to their sweeper lowers
`plan_answers` immediately, long before that sweeper wins the battle. Trading something for the
Pokémon that blocks our own sweeper raises `plan_late_sweep`. At team preview, the search tries the leads with
the same questions in mind. The plan is made again for every decision, so it follows the battle.

The plan is also made for each weather and terrain that a living Pokémon can bring. So the search sees what Pelipper's rain would do to
every fight ([more](team-styles.md#weather-and-terrain-in-the-plan)).

## Is it worth keeping? Sacrifices

A "sack" is a Pokémon you give up on purpose. Good players ask: can this one still do something, and
what do I get if I let it go? The plan answers that with calculations, not with a rule such as "always save
Pokémon above 20%". The same position, with the same guess of their sets, always gives the same answer.

For every Pokémon with 35% HP or less (`weak_ones` counts them):

| Weight | Question |
| --- | --- |
| `weak_strike` | How much HP can it still take from them before it goes down? It has to be faster, or have a priority move. This compares its Speed, Attack and boosts with the Speed, defenses and HP of every foe that is left |
| `weak_heals` | Can it get its HP back, with a move such as Roost or with Regenerator? |
| `weak_helps` | Can it help without much HP: burn or paralyze something, set or remove hazards, use Healing Wish, knock an item off, pivot out? |
| `weak_stuck` | Would Stealth Rock or Spikes finish it when it comes in? Then it can't do any of the above |

Whether the team *needs* it is `plan_answers` from the table above: it drops when the only answer to something is lost.

And what giving it up gains:

| Weight | Question |
| --- | --- |
| `plan_free_entry` | Our Pokémon in battle just fainted. How well does the best replacement, which comes in without taking a hit, do against the foe in front of it? |
| `plan_ready_sweep` | How far does our best sweeper get if it still has to switch in, and takes a hit for that? |

The search puts the two sides together. It plays out "keep it" and "let it go" a few turns ahead and
compares the positions they lead to.

**An example.** Iron Valiant has 10% HP left and faces Great Tusk. It is faster and Close Combat hurts, so
`weak_strike` is high: attack once more. Paralyzed, it would be slower, `weak_strike` is 0, and it is
better used to bring Kingambit in for free.

## When to set up

A move such as Swords Dance costs a turn and pays off later. Two more numbers help to judge the moment:

| Weight | Question |
| --- | --- |
| `plan_active_sweep` | How far does the Pokémon in battle get against everything they have left? |
| `plan_setup` | The same if it boosts right now, and the foe in front of it hits it once meanwhile |

## How much it counts

Nobody chose that by hand. The four numbers in the first table are weights like all the others (see [training](training.md)):
they come from practice battles, and `oubot train` keeps improving them. While all four are 0, no plan is made and
the bot plays exactly as before.

- The numbers for sacrifices and setting up are **off**, because they didn't win more battles so far. `--sacrifices yes`
  turns them on, `--vs-sacrifices yes` does so for the arena opponent. They are in `data/weights/gen9ou-sacrifices.txt`
  and `gen9ou-sacrifices-late.txt` ([experiment](experiments/2026-12-25-sacrifices.md)).
- `--plan no` forgets the plan, `--vs-plan no` does so for the arena opponent. The other weights were
  learned together with the plan, so this is weaker than weights learned without one.
- The battle log shows the plan after each decision: `Plan: Kingambit could win this late, Great Tusk
  is most in the way.`

## What it simplifies

- One-on-one fights use the usual damage of the best move. Healing moves only count for the last two weights.
  Status moves and switching are left to the search.
- Boosts do nothing against a Pokémon with Unaware, unless the attacker breaks abilities.
- When an item changes hands or is knocked off, the plan corrects for Choice items, Life Orb and Leftovers. It ignores
  other items that change, and that a Choice item allows only one move.
- A priority move, such as Sucker Punch, can finish a foe that is faster. It counts as if it always works,
  a little weaker for moves that can fail, and Psychic Terrain and abilities such as Armor Tail stop it.
- A sweeper has to beat everyone in a row, and each foe comes in unhurt by hazards.
- It judges the opponent's guessed sets, so it is only as good as the guess.
