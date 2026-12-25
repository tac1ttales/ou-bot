# Playing rated games

The ladder is Showdown's ranking. You search for a game, the server finds an opponent with a
similar rating, and your rating changes with the result. `./build/oubot ladder` does this. It
uses your own local server unless you tell it otherwise.

## Who the bot meets in public

Only two kinds of opponents: other registered bots, and people who typed `/allowbots`
([announcement](https://www.smogon.com/forums/posts/11180499/)). Everyone else is never matched
with a bot. So a search can take long, and at quiet times it may find nobody.

## 1. Register the bot first

Showdown requires this, and unregistered bots can be banned
([policy](https://www.smogon.com/forums/threads/initial-policy-on-bots.3789528/)).

You need two Showdown accounts, both with a password: your own, so the staff can reach you, and
one for the bot. They must have different names.

1. Open https://play.pokemonshowdown.com, choose a name for the bot, then click the name and
   register it. Use a password you use nowhere else. Do the same for your own account if you
   don't have one.
2. Type `/ht` in the chat box and press Enter.
3. Choose **Something else**, then **I want to register my bot**.
4. Enter the bot's name, and your own account's name as the contact.
5. Wait until the staff confirms it.

Read the policy yourself before you start, because the rules can change.

## 2. Install the encryption library

The public server only accepts encrypted connections. In the Ubuntu window:

```
sudo apt install libssl-dev
cmake -S . -B build
cmake --build build -j
```

`cmake` should print a line with `Found OpenSSL`.

## 3. Play one game

```
./build/oubot ladder --public yes --registered yes --name YOUR_BOT_NAME --games 1
```

It asks for the password. Nothing appears while you type, which is normal. The program sends it
only to Showdown's login page, encrypted, and never writes it to a file. It stays in memory while
the program runs, so the bot can log in again if your internet drops.

The bot then searches with one of its own teams, and prints an address where you can watch.

- **Ctrl+C once** stops searching, finishes the running games, then ends.
- **Ctrl+C twice** ends at once. The bot loses its running games on time unless you start it again soon.
- If it stopped in the middle of games, start it again right away with the same command, the same `--logs`
  and the same account. It goes back to those games first and saves them like any other. They don't count for `--games`.
  The running games are noted in `logs/ladder/running`.
- If the connection breaks, it reconnects and continues the battle. It keeps trying for two hours.
  A connection can also go dead without closing, for example when the laptop sleeps. The bot pings the server
  when it is quiet, so it notices that within about a minute of waking up.
- When nothing happens for five minutes, it prints a line such as `17:05 still running: 19 of 30 games
  started`, with how long it has been searching. If such lines stop, something is wrong.
- Keep the laptop plugged in and stop it from sleeping while the bot plays. A battle continues without
  you while it sleeps, and is lost when your clock runs out.
- If Showdown refuses a search, the program shows the reason and tries again a minute later. After three
  refusals it stops searching. "Too many searches" and a restarting server don't count.
- If Showdown drops a search without starting a battle, the bot searches again.

| Option | Meaning | Default |
| --- | --- | --- |
| `--games N` | games to play | 1 |
| `--parallel N` | games at the same time, 1 to 5 (Showdown's own limit is 5) | 1 |
| `--pause N` | seconds between two searches; at least 15, as Showdown allows 12 in 3 minutes | 20 |
| `--ms N` | thinking time per choice, in milliseconds. It thinks shorter when the battle clock runs low | 8000 for one game at a time, 4000 each for two, 3000 each for more |
| `--click-delay N` | on N% of its choices, wait a moment before clicking; 0 = never. See [below](#waiting-before-it-clicks) | 35 in public, 0 locally |
| `--logs DIR` | where the games are saved | `logs/ladder` |
| `--memory DIR` | where it remembers opponents from; see [memory.md](memory.md) | `logs` |

Start with one game at a time. Games at the same time share the processor and wait for each
other's thinking, so five games take longer per turn, but each choice still gets its full time.
When one game runs short of time, all of them think shorter until it has caught up. We found out why
that is needed on 2026-12-24: with five games between stall teams, one lost on time at turn 222,
because it waited for four games that still had plenty.

## Waiting before it clicks

A person who has decided still needs a moment to click. In public games, the bot does the same on about 35 of
100 choices: it has chosen, then waits before it sends the choice.

- **How long:** a random time, usually 1.5 to 5 seconds, at least 1 and at most 8.
- **Which choices:** picked at random. The bot doesn't look at the position, so a long wait doesn't mean that the
  choice was hard.
- **The battle clock comes first.** It waits at most a tenth of the time it has above one minute: 8 seconds with a full
  clock, 4 seconds with 100 seconds left, and nothing below 70. After a lost connection it answers at once.
- **Several games:** the others go on while one waits. The program notes when the choice is due and comes back to it.
- **Cost:** none with up to three games at once. With five, the clock is already tight, and the bot thinks about 6%
  shorter (2.12 instead of 2.25 seconds per choice in a calculation with 40-turn games). Use `--click-delay 0` to avoid that.
- Every wait is in the battle's log, as `## waited 2.4 s before clicking`. The saved thinking time doesn't include it.

It is off in the arena, in training and on a local server, where it would only slow the tests down. The code is
in `src/click_delay.cpp` (how long) and `src/battle_room.cpp` (holding the choice back).

## Challenge one account

`challenge --public yes` plays unrated games against an account you name, instead of searching. It
needs the same registration, encryption library and password as the ladder:

```
./build/oubot challenge --public yes --registered yes --user THEIR_NAME --games 1
```

Only challenge accounts whose owner said that challenges are welcome. For example, the author of
the bot Pokérus wrote that `fluttermanemain` is
[open to challenges from time to time](https://www.smogon.com/forums/threads/pokerus-selfplay-teambuilder-bot-reached-1-on-gen9-ou-ladder.3790884/).

- The account must be online. If it is offline, blocks challenges, says no, or doesn't answer within
  two minutes, the program tells you, takes the challenge back and stops. It doesn't keep asking.
- It plays one game at a time, with the ladder's thinking time, battle clock and reconnecting.
- The bot must not be logged in twice, so stop a running ladder session first (Ctrl+C once).
- `--games`, `--pause`, `--ms`, `--logs` and `--memory` work as in the table above. The games are saved in
  `logs/ladder` too, with the source `public challenge`. Your rating doesn't change.

## Let anyone challenge the bot

With `accept --public yes`, the bot waits online and anybody on Showdown can challenge it to an unrated
Gen 9 OU game. They don't need `/allowbots`, which is only for the ladder:

```
./build/oubot accept --public yes --registered yes --name YOUR_BOT_NAME
```

It stays open until you press Ctrl+C. The same account can't be logged in twice, so to play rated games
at the same time, open the ladder to challengers instead:

```
./build/oubot ladder --public yes --registered yes --name YOUR_BOT_NAME --challenges yes --parallel 3 --games 0
```

`--games 0` means until Ctrl+C. Challengers go first: when all places are taken by games and a search, the
bot takes the search back and plays the challenger.

What to tell people: **"Search for the user YOUR_BOT_NAME on Showdown, click Challenge, choose [Gen 9] OU and
one of your teams."** It only works while the program runs, and your laptop is awake.

- It plays at most `--parallel` games at once (3 for `accept`, at most 5), and one at a time with each person.
- It refuses other formats, custom rules, and challenges when it is full or stopping. It sends the person a
  private message with the reason, at most once a minute.
- It starts at most 10 games and searches in 3 minutes, because Showdown stops at 12. More challengers wait a moment.
- It turns the battle clock on, so somebody who walks away doesn't block a place for long.
- The games are saved in `logs/ladder` with the source `public accept`. Your rating doesn't change.
- `accept --parallel 3` without `--public yes` does the same on your local server.

## The data it saves

Every finished game adds to the folder. `accept` and `challenge` save the same files, and `arena` does when
you give it `--logs`, so local and public games can be used together.

| File | Contents |
| --- | --- |
| `<battle>.log` | the whole battle, and what the bot thought (lines starting with `##`) |
| `battles.csv` | one line per battle, to open as a spreadsheet |
| `games.jsonl` | one JSON object per line for programs: everything below |

Each object in `games.jsonl` has:

- **`version`:** which version of the bot played. `./build/oubot version` prints the one you have, and each log starts with it. Games before December 24, 2026, 22:00 UTC have none.
- **`reply`:** how much the bot relied on its prediction of the opponent, in percent; 0 = not at all. `reply_trial` is above 0 when
  the game was part of a trial; see [predicting-opponents.md](predicting-opponents.md).
- **The game:** `date`, `format`, `source` (such as `public ladder`), `side`, `result` (1 win,
  0 loss, 0.5 tie), `ending` (`played`, `forfeit` or `timeout`), `turns`.
- **Ratings:** `rating_before`, `rating_after`, `opponent_rating`. `null` means the server didn't say.
- **`opponent_bot`:** `true` for a registered bot, `false` for any other account, `null` when we
  couldn't find out. The bot asks Showdown's public user page in the background when a battle starts,
  so a slow page costs no thinking time. The star next to a name in a battle doesn't help here:
  both players have it. For older games: `node scripts/label_bots.js logs/ladder/games.jsonl`.
- **`team`:** our team. `opponent_team` is only there in local arena games, where we know it.
- **`opponent_seen`:** what each opposing Pokémon showed: moves, item, ability, Tera type and
  limits on its speed. Empty means it was never seen. Useful for predicting sets.
- **`opponent_skill`:** how carefully they chose; see [skill.md](skill.md).
- **`decisions`:** for every choice: the turn, what was `chosen`, and the `ideas` it compared, each
  as `[name, share of the search, estimated win chance]`. With `result`, this is what a neural
  network needs to learn which positions are good and which moves are worth a look.

The files contain opponents' names. Git ignores the `logs` folder, so they stay on your computer.
Chat is not saved.

## Try it locally first

Start your local server, open two Ubuntu windows, and run one line in each:

```
./build/oubot ladder --name Bot1 --team teams/smogon --games 3
./build/oubot ladder --name Bot2 --team teams/smogon --games 3 --logs logs/ladder2
```

The two bots find each other and play three rated games. This needs no account, no password and
no OpenSSL.

## How the login works

1. The game server sends a random text, the **challenge**.
2. We send name, password and challenge to Showdown's login page.
3. The login page answers with an **assertion**: the challenge and our name, signed so that nobody
   can fake it.
4. We pass the assertion to the game server. It checks the signature and lets us in, and never
   sees the password.

The code is in `src/login.cpp` (this exchange), `src/connection.cpp` (encryption) and
`Client::ladder` in `src/client.cpp` (searching and playing).

## What has been tested

Rated games, wrong passwords, untrusted servers, dropped connections and stopping were tested on
a local copy of the public setup, with real signed logins. Rated games have
also been played on the public server: 31 on 2026-12-24.

Open challenges were tested on the same kind of copy on 2026-12-24, with Showdown's limits on: several
people at once, wrong formats, custom rules, a challenge taken back, a full bot, stopping, ladder searches at the
same time, and connections that broke or went dead before, during and after accepting. Not yet in public.
