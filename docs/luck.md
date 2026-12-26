# Bad luck, and going in circles

## What the search does by itself

Every try of the search rolls the dice like the real game: critical hits (1 in 24), flinches, misses, burns, and the
damage roll. After millions of tries, each choice's win chance already includes how often luck goes
wrong. So the bot knows that Pyro Ball misses one time in ten.

What it doesn't see: when two choices have the same win chance, one of them can still depend on luck
much more. The search doesn't care. In a ladder game it had three choices at 75%, took Pyro Ball, missed, and
lost Cinderace. U-turn and Sucker Punch would have done the same job without that risk.

## `--safe yes`: the safe choice between equals

`src/luck.cpp` looks at the choices that the search finds equally good (at most half a point apart). For each one it rolls this turn
60 times against each likely reply, with several guesses of their team, and compares:

- the **usual** result: the average of all rolls,
- the **unlucky** result: the average of the worst tenth.

A choice replaces the best one only when its unlucky result is at least 10 points better and its usual result is no worse.
That happens about once per battle. The same position and guesses always give the same answer.

It is deliberately this careful. A first version also gave up a little win chance for safety, stepped in on 15% of all turns,
and lost clearly ([experiment](experiments/2026-12-25-luck.md)). Playing safe costs battles, because
the opponent gets those chances instead.

It is off: in 1,000 battles it won 479 and lost 521, so there is no sign that it helps. Playing out 191 of the turns
where it steps in gave the safer choice 1.4 points more, but anything between -0.6 and +3.5 fits that measurement.

## Going in circles

The search looks forward, so it doesn't know that it has been in this position before. In a test, two copies of the bot
switched between the same Pokémon for 400 turns, until Showdown called a tie at turn 1,000. One of them thought it was at 69%.

`src/circles.cpp` remembers every position of the battle. When the same one has come back ten times, the bot wants to switch once more, and
we are ahead, it searches again without that switch, and after twenty times without any switch. It takes the result if that still leaves it above 50%, because a
tie is worth 50%. The longer it goes on, the more it gives up to get out. A player who is behind keeps
going: for them a tie is good. Repeating a move doesn't count, because it uses up PP and so ends by itself. `--circles yes` turns this off.
