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

The bot then builds its teams, searches, and prints an address where you can watch.

- **Ctrl+C once** stops searching, finishes the running games, then ends.
- **Ctrl+C twice** ends at once. The bot then loses its running games on time.
- If the connection breaks, it reconnects and continues the battle.
- If Showdown refuses a search, the program shows the reason and stops searching.

| Option | Meaning | Default |
| --- | --- | --- |
| `--games N` | games to play | 1 |
| `--parallel N` | games at the same time, 1 to 5 (Showdown's own limit is 5) | 1 |
| `--pause N` | seconds between two searches; at least 15, as Showdown allows 12 in 3 minutes | 20 |
| `--ms N` | thinking time per choice, in milliseconds. It thinks shorter when the battle clock runs low | 8000 for one game at a time, 4000 each for two, 3000 each for more |
| `--logs DIR` | where the games are saved | `logs/ladder` |
| `--memory DIR` | where it remembers opponents from; see [memory.md](memory.md) | `logs` |

Start with one game at a time. Games at the same time share the processor and wait for each
other's thinking, so five games take longer per turn, but each choice still gets its full time.
When one game runs short of time, all of them think shorter until it has caught up. We found out why
that is needed on 2026-12-24: with five games between stall teams, one lost on time at turn 222,
because it waited for four games that still had plenty.

## The data it saves

Every finished game adds to the folder. `accept` and `challenge` save the same files, and `arena` does when
you give it `--logs`, so local and public games can be used together.

| File | Contents |
| --- | --- |
| `<battle>.log` | the whole battle, and what the bot thought (lines starting with `##`) |
| `battles.csv` | one line per battle, to open as a spreadsheet |
| `games.jsonl` | one JSON object per line for programs: everything below |

Each object in `games.jsonl` has:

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
a local copy of the public setup, with real signed logins. It has **not** played on the public
server yet. The first game there is the real test, so watch it.
