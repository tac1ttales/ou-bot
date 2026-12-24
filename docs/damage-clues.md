# Learning their sets from damage

> **Coming with the next version.** This is finished and tested, but the code in this repository does not have it yet.

If your attack should knock out a Pokémon and it survives, it is bulkier than you thought. If it
hits you far too hard, it probably has a Choice Band. Good players work this way, often with a damage
calculator open next to the battle. The bot now does the same after every hit.

## How it works

1. **A photo.** When an attack lands, `BattleView::noteDamage` keeps the position just before it: HP, boosts,
   weather, screens, Terastallization, and our own exact stats. Together with the damage, that is one
   `DamageClue`.
2. **Many guesses.** Before each decision, `BattleView::studyDamage` draws 200 to 1,000 complete sets for every
   opposing Pokémon with clues. They come from the same place as before: ladder statistics and written sets.
3. **The question.** Each guess is put into each photo. The damage formula gives the 16 amounts of
   damage that are possible, because every attack has a random roll from 85% to 100%. How many of the 16 match
   what really happened?
4. **The answer.** Sets that explain all the hits stay, and the others mostly drop out. The search
   then draws its guesses from the 60 that are kept.

A set that misses by about 3% still counts a little, because people use more ways to train a Pokémon than
our lists contain.

## An example

Our Dondozo is hit by an Extreme Speed from a Dragonite. On the ladder about 6% of Dragonite hold
a Choice Band. After one hit that is as hard as a Choice Band makes it, 85% of the bot's guesses hold one.
After a normal hit, none do.

## What is not a clue

- Damage from anything but an attack: Leech Seed, hazards, Life Orb, Future Sight.
- Attacks whose power depends on something we don't record, such as Avalanche, or on luck, such as Fickle Beam.
- A hit that a berry or Focus Sash changed.
- Hits by or against a transformed Pokémon, and hits by one that turned out to be a Zoroark.
- Hits by a Pokémon with Tera Stellar, because the game doesn't say which of its boosts are used up.

A knockout only says "at least this much".

## Which calculator?

The bot uses its own damage formula (`src/damage.cpp`), because it needs thousands of answers per
decision. Showdex, the browser extension whose home tab is called Hellodex, shows the results of a
damage calculator next to the battle. It is built on Smogon's calculator, `@smogon/calc`. We compared ours with version
0.12.0 of that in 39,732 new situations: 39,728 gave the same damage. The other four are not mistakes in our formula:

- Two are priority moves into Bruxish, whose ability blocks them. Our simulator handles that outside the formula.
- Two are Mold Breaker against Tablets of Ruin, where Showdown's own code ignores the ability, as ours does.

So the extension would add no information. It also only works inside a browser, and its AGPL licence
would come with any code we copied. Its documentation doesn't mention working backwards from the
damage to the set, which is the part that helps here.

## Switch

`--damage yes|no`, and `--vs-damage` for the opponent in the arena. The move advisor uses it too.
It takes about 7 milliseconds per decision, which comes out of the thinking time.

Results: [experiment](experiments/2026-12-24-damage-clues.md).
