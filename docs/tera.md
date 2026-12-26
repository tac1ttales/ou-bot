# Terastallization

Each player can Terastallize one Pokémon, once per battle. Its type changes, and that can turn a lost
fight around. So the bot asks four questions about the opponent's Tera, every turn.

## 1. Can they still do it?

The bot reads it from the battle log. Once somebody on their team has Terastallized, nobody else on that team can,
and the search stops thinking about it. The Pokémon keeps its new type for the rest of the battle, also after a switch.

## 2. Which type would it be?

The type is hidden until they use it. The bot draws it from a mix of three things:

- **What people build.** Smogon's statistics say which type each Pokémon's set has. They also count battles in which it was
  never used.
- **What people use.** `metatool tera` counts the types that really appeared in replays, once per team. A type that people
  build but rarely need shows up less there. The statistics weigh as much as 60 of those teams (`mixTeraTypes` in
  `src/set_predictor.cpp`).
- **What this team looks like**, through its [framework](frameworks.md): its teammates, and the item and moves we have seen.

If the bot met this player before, it also [remembers](memory.md) the type they showed.

## 3. Would it help now?

The search plays every Terastallization out, for both sides, with the type each imagined team has. Zamazenta
against Primarina's Moonblast is a good example. It normally takes double damage. As a Steel type it takes half.

## 4. Would a person do it?

The [model of what people do](human-replays.md) tells the search what to look at first. For Tera it looks at:

| Name in `human_model.txt` | Question |
| --- | --- |
| `teraKnocksOut`, `teraSaves` | does it turn a hit into a knockout, or survive one? |
| `terafact safer` | how much less does the best hit against it do? |
| `terafact stronger` | how much more does its own move do? |
| `terafact raises`, `raisesSafer` | does it raise its stats in the same turn? |
| `terafact healthy`, `lastPokemon`, `teraLate` | is it worth it for this Pokémon, or should somebody else get it? |
| `terauser garganacl` | how much do people like to use it on this Pokémon? |

The last one differs a lot. Of 100 teams with Garganacl, 48 use their Tera on it. With Great Tusk it is 7.

## See it in the log

```
| Tera: 30% that they Terastallize now. Type if they do: Steel 76%, Fire 24%.
```

## A mistake that this fixed

The bot thinks about eight versions of their team at once. The versions learn from each other, because Body Press is
about as good whatever the rest of the set is. But "Body Press and Terastallize" was one choice for all
of them. In some versions Zamazenta became Steel, which saved it. In others it became Fire, which didn't help. The average looked
bad, so the bot thought that nobody would do it. Now only versions with the same Tera type learn from each other
(`placeOf` in `src/search.cpp`).

What all of this changed: [experiment](experiments/2026-12-25-tera.md).

## Tera Stellar

This type strengthens each type of move once: moves of its own types from 1.5 to 2 times, others from 1 to 1.2 times. The bot
remembers which ones are used up. It is rare: 45 of 32,458 Terastallizations.
One gap is left: when an ability changes a move's type (Pixilate and the like), the bot reads the wrong type as used up.
