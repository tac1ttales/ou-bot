# Playing stall

A stall team wins slowly. Its Pokémon take hits, heal, and let poison, hazards and empty moves do the
work. Such a battle lasts 90 to 100 turns, three times as long as others. That makes stall hard for a
program that looks a few turns ahead, and useful for one that learns: a long battle punishes every
small mistake.

## What older generations taught

Each generation had its own way to stall. The bot plays the current one, Gen 9 OU, so we took over the
ideas, not the rules.

| Generation | The idea | In Gen 9 |
| --- | --- | --- |
| 2 (Gold, Silver) | Everything heals with Rest. Skarmory sets Spikes, a ghost keeps them there | Rest and Sleep Talk on Dondozo |
| 3 (Ruby, Sapphire) | Skarmory and Blissey: one wall for each kind of attack | Corviknight or Skarmory with Blissey |
| 4 (Diamond, Pearl) | All hazards at once, and forced switches (Whirlwind, Roar) that make every one count | `dpp_hazards` |
| 5 (Black, White) | Regenerator: healing by switching. Unaware: boosts don't matter. Poison Heal Gliscor | Toxapex, Dondozo, Gliscor, on almost every stall team |
| 6 (X, Y) | Magic Bounce sends hazards and poison back. Traps remove the one Pokémon that breaks the team | `magic_bounce` with Hatterene |
| 7 (Sun, Moon) | Emptying moves: with Pressure or Protect, a strong move is soon used up | Protect on Gliscor |
| 8 (Sword, Shield) | Heavy-Duty Boots: hazards stop hurting, so nobody has to clear them all day | boots on most walls |
| 9 (Scarlet, Violet) | Two Unaware walls, two ways to remove hazards because Gholdengo blocks Defog, Terastallizing to change a weakness | `soul_tax`, `double_removal` |

`teams/stall` holds 14 such teams. Ten are published teams, four are our own mixes of an older idea with
today's Pokémon.

## What the bot learned

**Unaware.** The [game plan](game-plan.md) thought that a Kingambit with +6 Attack beats Dondozo. Dondozo
has Unaware, so those boosts do nothing against it. Now the plan knows, and it also knows the exceptions,
such as Mold Breaker.

**Holding out.** The plan compared Pokémon as if both only attack. A wall doesn't have to win that fight.
It only has to take less damage per turn than it heals. So there are two new facts:

| Weight | Question |
| --- | --- |
| `plan_holds` | Against how many of their Pokémon can one of ours stay in by healing? |
| `plan_holds_easily` | Against how many of them with turns to spare for something else? |

**Playing against walls.** Two ladder losses showed that the bot misjudged walls on the other side:

- It kept using Calm Mind in front of Dondozo and thought it was winning. The judge in `evaluation.cpp` gave
  Suicune about 130 points for those boosts, more than for a whole healthy Pokémon, although Dondozo's Unaware
  ignores them. Now boosts count nothing while a Pokémon with Unaware is in battle. They count again when it leaves.
- It hardly considered Trick against Garganacl. A Choice item allows only one move until the Pokémon switches out, so
  a wall that is given one can't attack, heal and protect itself any more. The bot saw only "it has an item", which
  is even a small bonus. The new weight `tied_wall` takes 50 points from a Pokémon that holds a Choice item, has two or
  more moves that don't do damage, and can't pass the item on with Trick itself.

How we found this and what it changes is in [the experiment](experiments/2026-12-26-walls.md).

**What matters to a stall team.** `data/mastery/gen9ou/styles/stall.txt` holds extra points for whole
stall teams, learned the same way as for [a single team](mastery.md), but from many teams at once. The bot
recognizes a stall team by its sets and uses those points, also for a team that it has never seen. A team
that has its own practice file uses that one instead. `--style-practice no` turns it off.

## Does it work?

Yes. On a real server, all 14 teams together won 72% of 280 battles against teams that people bring, and 67%
of 160 before. The best one, `status_spam`, won 301 of 400 against the bot's own team pool, so it is now one of the
[master teams](masters.md). All numbers are in
[the experiment](experiments/2026-12-25-stall.md).

## Learn it again

```
./build/oubot master --together stall --team teams/stall --cores 10
```

This plays with all teams of the folder in turn and saves one file for the whole style. Other styles work
the same way, for example `--together rain` with a folder of rain teams.
