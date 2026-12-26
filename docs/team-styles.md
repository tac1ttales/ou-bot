# Strong team styles

Some teams are strong because of an idea that all six Pokémon share. A rain team wins while it rains. A stall team wins because
nothing dies. The bot has to notice such an idea, play against it, and use it when its own team has one.

It does that in three places:

1. **Recognize.** At team preview and again every turn, it works out what the opponent's team is built around, and guesses the
   hidden sets to match. See [frameworks](frameworks.md).
2. **Judge.** Every position the search reaches gets points for what these styles are worth right now. That is this page.
3. **Plan.** The [long-term plan](game-plan.md) compares every pair of Pokémon with the weather and terrain that is there.

Judging and planning treat both sides the same way. So the bot protects its own rain, and also wants the opponent's to end.

## All styles

| Style | How it is recognized | What the bot counts while judging |
| --- | --- | --- |
| sun, rain, sand, snow | who brings it | turns left, times how many living Pokémon profit; whether it can come back; every one-on-one fight in it |
| Electric, Grassy, Misty and Psychic Terrain | who brings it | the same as for weather |
| Trick Room | who has the move, and how slow the team is | the plan turns around who moves first |
| Aurora Veil | the move | turns left, and living partners that raise their stats behind it |
| Reflect and Light Screen | the moves | the same |
| Sticky Web | the move | who still has to come in, and which foes we now outspeed |
| Spikes and hazard stack (two kinds of hazards) | moves, or Toxic Debris | who still has to come in, and more when nobody alive can remove them |
| Heavy-Duty Boots on four or more | how common the item is | boots while hazards are there or can come |
| Regenerator on two or more | the ability | each living one is worth more, and late in a battle its lost HP counts less |
| Wish, and Wish with Regenerator | move and ability | a Wish on its way |
| stall, and a fat core (four that heal themselves) | playstyle and moves | each living healer is worth more; late in a battle its lost HP counts less; healing moves that run out |
| balance, bulky offense, hyper offense | playstyle | the plan: who beats whom, and who can win late |
| setup on four or more | the moves | boosts, and how far a sweeper would get |
| paralysis on two or more | the moves | each paralyzed Pokémon; the plan halves its speed |
| Toxic on two or more, Hex and status | the moves | each status; the plan takes poison and burn off every turn |
| pivots on four or more, such as U-turn | the moves | the search looks at each switch itself |
| Knock Off on three or more | the move | whether each Pokémon still has its item |
| trapping | Magnet Pull and other abilities, or moves | the search |
| Future Sight | the move | a hit on its way |
| Tailwind | the move | turns left |
| Baton Pass, Shed Tail | the moves | not allowed in Gen 9 OU, so only for other formats |

## The facts about styles

`StyleFacts` (`include/style_facts.h`, `src/style_facts.cpp`) works once per decision. It asks for each Pokémon: do you
profit from rain? Do you heal? Can you remove hazards? After that, each position only needs a few additions.

"Profit" is a number. Barraskewda gets 2 points in rain for double speed and 1 for its Water attacks. Volcarona loses points there. The sum
over the living Pokémon is `weather_gain`. When Barraskewda faints, the same rain is worth less.

Nobody typed in what the sums are worth. That came out of 16,000 practice battles in which most teams had one of these styles. The numbers are at the
end of `data/weights/gen9ou.txt`, and those for the end of a battle in `gen9ou-late.txt`. Two examples: a living Pokémon with Regenerator is worth
about 14 points more than another one, where a healthy Pokémon is about 128. Hazards that nobody can remove cost 5 points more
for each Pokémon that they would hurt.

We also tried five facts that are not in the code any more, because they predicted nothing new: Trick Room turns for the slower team, foes
that a paralyzed Pokémon no longer outspeeds, targets for Hex, partners that need a Wish, and foes that can be trapped.

**A trap.** Teams with three Regenerator Pokémon may win more often because they are good teams. That is true but useless: the bot can't change its
team during a battle. So the learning also got what each team had at the start, as separate numbers that we then threw away.
What is left says what a *change* during the battle is worth.

## Weather and terrain in the plan

The plan is made once per decision. Before, it only knew the weather at that moment. When the search let Pelipper come in, the
plan still thought of a dry field. Now the plan is also made for each weather and terrain that a living Pokémon can bring, and for the
time after the current one ends.

## Switches

- `--styles no` and `--vs-styles no`: judge without the facts about styles
- `--plan-fields no` and `--vs-plan-fields no`: plan only for the weather and terrain that is there now

Results: [experiment](experiments/2026-12-25-team-styles.md).
