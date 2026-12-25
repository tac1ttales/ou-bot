# Learning from losses

After a defeat, a good player goes back to the turn where it went wrong. ou-bot does that too:

1. During the battle it remembers every decision, with some guesses at the opponent's whole team.
2. When it has lost, it finds the three turns where its winning chances dropped most.
3. It thinks about each of them ten times longer than it could during the battle.
4. The answer is a lesson: how good the position really was, and what would have been better.

One long look at the right position teaches more than "we lost", which also depends on luck.

## Two places where it learns this way

**While practicing a team** ([mastery.md](mastery.md)), it studies every lost practice battle, 16 times
longer than normal. That is always on; `--study 0` turns it off.

**In real games**, when you ask for it:

```
./build/oubot accept --team teams/mastered --mastery data/mastery/gen9ou --lessons training/gen9ou/lessons.txt
```

It studies in the background after each lost game and writes the lessons into that file. When it
starts the next time, lessons about a practiced team correct what it knows about that team. On the ladder it
uses them from the next game on. Lessons about other teams are kept, but change nothing yet.

You can read the file. One line per lesson:

```
turn 14 kingambit greattusk swordsdance suckerpunch 0.7200 0.5400 0.0610 | the six species | facts .
```

Turn 14, Kingambit against Great Tusk. It played Swords Dance; Sucker Punch was better by 6 points of win
chance. It thought it was at 72% and really was at 54%. The facts at the end are what the judge
knew about the position.

## What we tried

| Idea | Result |
| --- | --- |
| Correct the general weights with 2,997 lessons from 1,000 games | Weaker: won 46% of 2,000 against the weights before. Studying only losses made it too gloomy about every lead |
| The same without the gloom | No gain: won 48.6% of 1,600 |
| Remember "in this matchup, that move was wrong" | No gain: over 3,596 other positions the choices got better by 0.02 points of win chance at most |
| Correct what it knows about one team | Predicts winners a little better, but doesn't win more: +0.3 points (1.7) with the stall team. It is what the bot does now |

For the last one we measured how well the bot predicts the winners of 2,500 games against teams it
never practiced against. Lower is better, and it started at 0.4272:

| Learned from | Only who won | And the lessons from losses |
| --- | --- | --- |
| 1,000 games | 0.4250 | 0.4221 |
| 3,000 games | 0.4168 | 0.4153 |
