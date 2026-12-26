# Seeing through Zoroark's disguise

Zoroark's ability, Illusion, makes it look like one of its teammates. The battle messages lie too: they say "Ursaluna used
Bitter Malice" when it was Zoroark. Hisuian Zoroark is Normal and Ghost, so Fighting moves do nothing to it.

The project owner saw what that did to the bot. Zamazenta used Close Combat again and again on Pokémon that looked weak to it, and it never worked.
The bot believed what the messages said. It never asked: is this really Ursaluna?

## The rules of the disguise

- Zoroark looks like the **last** Pokémon of its team that hasn't fainted. If Zoroark itself is the last one, there is no disguise.
- We can't see the order of their team, and team preview doesn't show it either. But the order only changes in one way: whoever comes in trades places
  with the one that leaves.
- The HP and the status that we see are Zoroark's own.
- A hit that does damage ends the disguise. Poison, sand or Stealth Rock don't.

## Two views of one battle

When their team has a Zoroark (or Zorua), the bot keeps two views each time that somebody comes in:

1. It is what it looks like.
2. It is Zoroark, and the Pokémon that it looks like still sits on the bench, exactly as we last saw it.

Then it works out how well each view explains what happens (`BattleView::studyMask` in `src/disguise.cpp`):

| Hint | Example |
| --- | --- |
| Moves | Ursaluna can't learn Bitter Malice. `data/gen9/learnsets.json` lists every move that each Pokémon can have. |
| Immunity and damage | Close Combat did nothing. Ursaluna can't explain that, Hisuian Zoroark can. |
| HP and status | Corviknight left with 100% and "Corviknight" comes back with 20%. |
| Quiet abilities | Tyranitar came in, but there is no sandstorm. |
| Items | "Dragapult" shows Heavy-Duty Boots, but we already knocked off Dragapult's item. |
| Speed | It moved before something that the real one can't outrun. |
| The order of their team | We saw Zoroark look like Kingambit. Nothing behind Kingambit can be healthy, so next time it will probably look like Kingambit again. |

Each hint makes one of the views more likely by some factor, and the bot multiplies all of them. The result is a chance, for example 97%.

Two things prove that it is the real one: its own ability is announced, or a hit does damage and the disguise doesn't break.

## Acting on it

The search plays each decision in several guessed worlds. If the chance is 97%, then Zoroark is the one on the field in about 97% of those worlds. There
Close Combat does nothing, so the search picks something else. Even before any hint, some of the worlds have a Zoroark in them (about 23% at the
start of a battle), so a move that is good against both is worth a little more.

Zoroark also counts on not being recognized. In battles between people it stays in 81% of the time while it is disguised, even when we could knock it out.
A search that expects perfect play doesn't know that: it thinks Zoroark will run away. So in 75% of the tries it now expects Zoroark to stay
(`kStaysDisguised` in `src/battle_view.cpp`).

## When it leaves without breaking

Then we never learn for sure who it was. So the bot keeps up to six **stories** about the battle, each with its own HP, status and moves for everybody:
"the first Ursaluna was real and the second one was Zoroark", or the other way around. Every new Pokémon that comes in fits some stories better than others.
Those that don't fit any more are dropped.

When the disguise breaks, Zoroark gets everything that we saw: its HP, its status, its moves. The Pokémon that it looked like gets back what it had before.
The old version left all of that with the wrong Pokémon, and for a moment it even thought that Zoroark had 0 HP.

## The mistake behind it

There was a second cause. The bot does [look for reasons](surprises.md) when a move does something unexpected. But when it had expected a **knockout**, it
didn't compare: in its own test plays the target fainted, in the battle it didn't, and it left that case to the damage clues. No damage means
no damage clue, so it learned nothing. That happened exactly where Close Combat looked best. Now "a knockout that did no damage at all" counts as a surprise too,
with or without a Zoroark.

## In the log

`Surprise: this ursaluna may be zoroarkhisui in disguise (97%)`

## What it doesn't do yet

- Our own bot doesn't know how to *use* Illusion. Our teams have no Zoroark.
- When the search imagines a Zoroark coming in from the bench, it comes in without a disguise.
- If a team has both Zorua and Zoroark, the bot only expects one of them at a time.

## Switch

It belongs to `--surprises yes|no`.

Results: [experiment](experiments/2026-12-26-disguise.md).
