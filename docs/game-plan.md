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
status, and works out four things for each side:

| Weight | Question |
| --- | --- |
| `plan_duels` | How much HP do we keep in one-on-one fights, averaged over every pairing? |
| `plan_answers` | How much does our best answer to each of their Pokémon keep? |
| `plan_late_sweep` | How far would our best sweeper get against everything they have left, alone? It may use a boosting move first. Counts more as fewer Pokémon are left |
| `plan_active_duel` | Who wins if the two in battle now fight it out? |

Both sides are described the same way, so the bot asks "what is *their* plan?" just as often as
"what is mine?".

This is why it changes decisions. Losing the only good answer to their sweeper lowers
`plan_answers` immediately, long before that sweeper wins the battle. Trading something for the
Pokémon that blocks our own sweeper raises `plan_late_sweep`. At team preview, the search tries the leads with
the same questions in mind. The plan is made again for every decision, so it follows the battle.

## How much it counts

Nobody chose that by hand. The four numbers are weights like all the others (see [training](training.md)):
they come from practice battles, and `oubot train` keeps improving them. While all four are 0, no plan is made and
the bot plays exactly as before.

- `--plan no` forgets the plan, `--vs-plan no` does so for the arena opponent. The other weights were
  learned together with the plan, so this is weaker than weights learned without one.
- The battle log shows the plan after each decision: `Plan: Kingambit could win this late, Great Tusk
  is most in the way.`

## What it simplifies

- One-on-one fights use the usual damage of the best move. Healing moves, status moves and
  switching are left to the search.
- A priority move, such as Sucker Punch, can finish a foe that is faster. It counts as if it always works,
  a little weaker for moves that can fail, and Psychic Terrain and abilities such as Armor Tail stop it.
- A sweeper has to beat everyone in a row, and each foe comes in unhurt by hazards.
- It judges the opponent's guessed sets, so it is only as good as the guess.
