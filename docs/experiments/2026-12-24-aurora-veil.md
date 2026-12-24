# 2026-12-24: Why did the bot think its own Aurora Veil was bad?

## Question

The project owner asked whether the bot takes screens, Aurora Veil and Sticky Web into account. It knew the rules, but
one of its learned numbers was odd: every turn of our own Aurora Veil counted as **19 points lost**. Aurora
Veil halves damage, so it should help. What went wrong?

## What we found

The bot learns its numbers from battles against itself. Of 932,294 practice positions, **only 42** had an Aurora Veil up. So the
number came from a few battles that happened to be lost, and not from Aurora Veil. It also kept itself
wrong: a bot that thinks Aurora Veil is bad doesn't use it, so it never sees that it works.

## What we did

- Put a Pokémon with Aurora Veil, Reflect and Light Screen, Sticky Web or Tailwind on teams at random.
- Let the bot believe that these moves help, so that it used them. It played about 4,000 battles.
- Learned only these numbers again. We also kept count of who had such a Pokémon at all, because
  putting a strange Pokémon on a team can make the team weaker, and Aurora Veil shouldn't get the blame.

| Points per turn left | Before | Measured | Now |
| --- | --- | --- | --- |
| Aurora Veil | -19.0 | 9.3, give or take 2.6 | 9.3 |
| Reflect | 1.1 | 3.6, give or take 2.9 | 3.6 |
| Light Screen | 3.0 | 5.6, give or take 2.8 | 5.6 |

A healthy Pokémon is worth about 135 points. Sticky Web already counted as -42 for each Pokémon that still has to
come in, and the new battles said -32, give or take 4. That is close enough to leave it. Tailwind was too rare to say anything.

## Does it win more?

In our simulator, with hidden sets, a screens Pokémon on both teams, the same teams for both and 30 ms per choice, the new numbers won
**595 and lost 504**, with 1 tie (54%, likely range 51 to 57%). The match was planned longer and stopped when the result was clear enough.
Most real teams have no screens, so on the ladder the gain is much smaller.

## What to remember

A learned number is only as good as the number of times the bot saw the thing. Rare things need practice of
their own.
