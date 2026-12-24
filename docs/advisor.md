# The advisor: move suggestions for a battle you play yourself

You play against a friend in your browser. After each turn you copy the page and paste it into
the advisor, and it suggests a move with its reasons. You click the moves yourself. Your friend
only needs Showdown in a browser, with nothing to install.

## When you may use it

- **Only in unrated games against a friend who knows about it and agrees.**
- **Never on the ladder or in tournaments**, and not against strangers.
- On public Showdown, only if Showdown's staff said that this use is fine. On your own server you
  need nobody's permission.

The advisor has no connection to Showdown. It reads what you paste and prints text.

## Start it

In the Ubuntu window, in the bot's folder:

```
./build/advisor
```

The first time, it asks for your team. In Showdown, open **Teambuilder**, open your team, click
**Import/Export**, click in the text, press Ctrl+A and Ctrl+C. Then paste it into the Ubuntu
window with **Ctrl+Shift+V** or a right click. It remembers the team for next time.

You don't need the Showdown server from [local-server.md](local-server.md) for this.

## Each turn

1. Wait until Showdown asks for your move ("What will Great Tusk do?").
2. **Double-click any word in the battle's text**, the part that says things like "Turn 5".
   Without this, the next step only selects the empty chat box.
3. Press **Ctrl+A**, then **Ctrl+C**. This copies the whole page.
4. Click the Ubuntu window and paste (Ctrl+Shift+V or right click).

You get something like this after about 3 seconds:

```
You: Great Tusk 16%, 6 left   Them: Samurott 49%, 6 left
Turn 2: Headlong Rush  (45% to win)
  - Headlong Rush does about 56-72% to Samurott-Hisui, which knocks it out.
  - You are faster than Samurott-Hisui.
  - Its biggest threat to Great Tusk is Razor Shell: 100% (already seen).
  Next best: switch to Kingambit (45%), switch to Ogerpon-Wellspring (45%)
```

Do the same before the battle, when you choose who starts, and when one of your Pokémon faints.
After a U-turn or similar move, copy when Showdown asks who comes in.

Compare the first line with your screen. If an HP number is wrong, type `me 62` or `them 45`.
Other commands: `again` thinks once more, `new` starts another battle, `team` changes your team,
`quit` stops. `./build/advisor --ms 6000` thinks 6 seconds instead of 3.

Leave the battle timer off, or agree on it with your friend: copying takes time.

## How to read the advice

- **"45% to win"** is the bot's own estimate against a strong opponent, not a promise. When the
  next best moves are within a few percent, they are about equally good.
- Damage is a range because the dice and the opponent's training are unknown.
- **"already seen"** means they used that move in this battle. **"not seen yet, 62% likely"** is a
  guess from what people usually run.

## What the page leaves out

The battle's text gives the damage of attacks as a percentage. It gives no numbers for healing,
poison, burns, entry hazards or recoil. The advisor works those out from the rules. When you copy
the whole page, it also reads the real HP of the two Pokémon on the field, which corrects small
errors. It can't see these things:

- the HP of a Pokémon on the bench, if it changed in a way the text doesn't mention
- a Zoroark in disguise, until the disguise ends
- your opponent's items and moves before they show, the same as you

You can also copy only the newest turns. If a turn is missing, it says so.

## How it was tested

- 180 bot battles were shown by Showdown's real page, copied, and compared with the server's own
  record at 12,820 points. HP was within 2 percentage points at 97% of them, without the
  correction from the screen. Sixty used sample teams on both sides; the others had a random
  opposing team and nicknames.
- Three whole games against the bot were played through the real page on a local server, following
  every suggestion: 84 decisions, and each suggested choice was one that Showdown offered.
- It was not tested on the public site, and only in English.

## The code

| File | What it does |
| --- | --- |
| `src/log_reader.cpp` | turns the page's sentences back into the server's lines |
| `data/battle_text.txt` | those sentences, exported by `scripts/export_battle_text.js` |
| `src/advisor.cpp` | keeps the battle, asks the search, explains the result |
| `src/advisor_main.cpp` | the window you paste into |
