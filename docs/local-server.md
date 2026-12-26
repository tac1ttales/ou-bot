# The local Showdown server, from zero

## What a server is

A server is a program that keeps running and waits for other programs to talk to it.
Pokémon Showdown works this way. The website you see in your browser is the *client*: it
draws the battle and has the buttons. The *server* knows the rules, rolls the dice,
decides what each move does and tells both players what happened.

Showdown's server is free and open source, so we can run our own copy. "Local" means that
it runs on your computer and only you use it. Nothing our bots do on it touches the real
ladder, and no account is needed.

```
 our bot  ----\                        /----  another bot
               >---- local server ----<
 (choices)    /      (the referee)     \----  your browser, watching
```

Two words you will see:

- **localhost** is the name every computer uses for itself. It is also called `127.0.0.1`.
- **port 8000** is a numbered door. Many programs can listen on one computer, each at its
  own number. Showdown uses 8000.

So `http://localhost:8000` means "the program listening at door 8000 on this computer".

## Set it up on a Windows laptop

Everything runs in WSL, which is a real Linux inside Windows. The commands below were
tested on Ubuntu 24.04, the same system that WSL gives you, but not on your laptop.

### 1. Install Linux in Windows (once)

Open the Start menu, type `PowerShell`, right-click it, choose *Run as administrator*, and run:

```
wsl --install -d Ubuntu-24.04
```

Restart if it asks. Then open **Ubuntu** from the Start menu and pick a user name and a
password. The password stays invisible while you type it. All the other commands go into
this Ubuntu window.

### 2. Install the tools (once)

```
sudo apt update
sudo apt install -y build-essential cmake curl
curl -fsSL https://deb.nodesource.com/setup_22.x | sudo -E bash -
sudo apt install -y nodejs
```

| Tool | Why |
| --- | --- |
| `build-essential`, `cmake` | the C++ compiler, and the tool that tells it what to build |
| `nodejs` (version 22) | runs JavaScript programs, and Showdown's server is one |

`node --version` should now answer with `v22` or higher.

### 3. Get the server (once)

```
mkdir -p ~/showdown
cd ~/showdown
npm install pokemon-showdown@0.11.11
cd node_modules/pokemon-showdown
mkdir -p logs/repl config/chat-plugins
cp config/config-example.js config/config.js
echo "exports.bindaddress = '127.0.0.1';" >> config/config.js
```

- `npm install` downloads the server, already built. The version is fixed so that your
  results can be compared with ours.
- `mkdir` makes two folders that the download lacks. Without them the server stops with
  an error about `logs/repl`.
- `cp` makes the settings file from the example that comes with the server.
- The `echo` line adds one setting: only listen to this computer. Without it, others on
  your Wi-Fi might be able to connect.

**For Pokémon Champions** you need a newer server than the npm download, which refuses some of the
items that Champions teams use. Get today's version from GitHub instead, into its own folder:

```
sudo apt install -y git
git clone --depth 1 https://github.com/smogon/pokemon-showdown.git ~/showdown-new
cd ~/showdown-new
npm install
node build
cp config/config-example.js config/config.js
echo "exports.bindaddress = '127.0.0.1';" >> config/config.js
```

It plays Gen 9 OU too. Start it from `~/showdown-new` with the command below. Run only one server at a
time, because both use door 8000.

### 4. Start it (every time)

```
cd ~/showdown/node_modules/pokemon-showdown
node pokemon-showdown start --no-security 8000
```

It is ready when it says `Test your server at http://127.0.0.1:8000`. The window stays
busy, because the server keeps running in it. Stop it with `Ctrl+C`.

`--no-security` lets anyone pick any name without a password, and turns off the limit on how
fast somebody may send messages. Our bots need both. It is also why this server should never be
open to the internet.

### 5. Build the bot (once, and after every change to the code)

Open a second Ubuntu window. Go to the folder with the bot's code, then:

```
cmake -S . -B build
cmake --build build -j4
```

#### A faster build

The bot plays better when it can think more, so a faster program is a stronger bot. This command takes about twice as long as
the two above and replaces them:

```
./scripts/build_fast.sh
```

This is called **profile-guided optimization**. A compiler turns C++ into instructions for the processor, but it has to guess
which parts will run a lot. So the script lets it find out:

1. It builds a bot that counts how often each part of its own code runs.
2. That bot thinks for about ten seconds. The counts are the *profile*.
3. It builds the bot again with the profile. The compiler puts the instructions that run most next to each other, and makes the
   usual way through each `if` the quickest one. It's like moving the tools you always need to the front of the drawer.

The last build may also use every instruction that your own processor knows (`-march=native`). The rules for choosing a move stay the
same, the bot only gets through them faster, so it looks at more positions in the same time. On our test computer it looked at 196,000 positions per second instead of
147,000. `./build/oubot speed` measures yours. The program then runs only on computers with the same kind of processor, so build
again on another one. It needs the compiler g++.

### 6. Let two bots battle

```
./build/oubot arena --games 1 --ms 3000 --logs logs
```

The bot first builds its own teams, which takes a minute or two. Then it plays against a
simple one that always picks the strongest hit. `--ms 3000`
gives each choice 3 seconds, which is slow enough to watch. Add `--vs search` to let our
bot play against itself.

## Watch and play in your browser

**Live.** While the server runs, open `http://localhost:8000` in Chrome. It sends you to an
address that ends in `psim.us`. That is Showdown's normal website, talking to *your*
server, so you need internet for the page itself. If Chrome asks whether the site may reach
devices on your local network, allow it: the "device" is your own server. When a battle
starts, the bot prints its address, such as `watch: http://localhost:8000/battle-gen9ou-1`.
Open that address to see the battle with Showdown's normal pictures and animations.
In the Ubuntu window, hold Ctrl and click the address, or copy it with `Ctrl+Shift+C`. Don't copy
with plain `Ctrl+C`: there it means "stop this program", so the bots leave in the middle of the
battle. If you
arrive late, it plays the turns you missed first.

**Play against the bot.**

1. Start it with `./build/oubot accept` and wait until it says **Ready**. Building its teams takes a
   minute or two, and until then it is not on the server.
2. In the browser choose any name that nobody has registered on Showdown, but not the bot's name.
3. Make a Gen 9 OU team in the Teambuilder, or import `teams/offense.txt`.
4. Click *Find a user*, type `playboiconnie`, and click *Challenge*.
5. **Change the format from Random Battle to [Gen 9] OU**, pick your team, and click *Challenge* again.

The bot's window shows every challenge. If it refuses one, it says why there and in the Lobby.
"Somebody is already using the name" means that another copy of the bot is still running, or that
you picked its name in the browser.

The bot saves these games in `logs/games` and remembers you from them.
[memory.md](memory.md) explains what it keeps and how to switch that off.

**Later.** Every saved log can become a page that you open with a double click and step
through:

```
node scripts/make_replay.js replay.html logs/battle-gen9ou-1.log
explorer.exe replay.html
```

The page uses Showdown's own replay player, so it needs internet for the pictures, and shows
both teams below the battle. Nothing is uploaded. Add `--simple` before `replay.html` for a
plain page that works offline.

## What a battle looks like to the server

A battle is a short conversation in text. Here is our bot's side of one turn:

```
server:  |request|{"active":[{"moves":[{"move":"Swords Dance", ...}]}], ...}
bot:     /choose move 2
server:  |move|p1a: Kingambit|Kowtow Cleave|p2a: Tornadus
server:  |-damage|p2a: Tornadus|0 fnt
server:  |faint|p2a: Tornadus
```

1. The server sends each player a **request**: their team and what they may do now.
2. Each player answers with one **choice**. Neither sees the other's until both are in.
3. The server works out the turn and sends both players the **log** of what happened.
4. This repeats until one side has no Pokémon left.

`src/battle_room.cpp` holds our half of this conversation. The server's half is documented in
`PROTOCOL.md` and `sim/SIM-PROTOCOL.md` in the server's folder.

## Five battles at a time, as data

```
./build/oubot arena --vs search --vs-team random --games 100 --parallel 5 --threads 1 --ms 300 --seed 1 --logs data1
```

- `--parallel 5` keeps five battles going until all 100 are done.
- `--threads 1` gives each bot one processor thread. Both bots in a battle can think at the
  same time, so five battles use up to 10 threads.
- `--seed` picks the random teams. Use a new number and a new folder for every run, or you
  get the same teams again.

The folder then has one `.log` file per battle, with everything that happened and what the
bot thought, and `battles.csv` with one line per battle: result, turns, settings, both teams.
`games.jsonl` has the same battles in full for programs, including every decision;
[ladder.md](ladder.md#the-data-it-saves) lists what is in it.

What it needs, measured on a 4-core cloud machine (Intel Xeon, 2.1 GHz):

| | processor in use | memory |
| --- | --- | --- |
| Showdown server, 1 battle | 0.01 core | about 0.8 GB |
| Showdown server, 5 battles | 0.05 core | about 0.8 GB |
| Our bot against maxdamage, 1 battle | 1 core | 70 MB |
| Our bot against maxdamage, 5 battles | up to 5 cores | 210 MB |
| Our bot against itself, 1 battle | 1.8 cores | 120 MB |
| Our bot against itself, 5 battles | up to 10 cores wanted; it took all 4 it could get | 320 MB |

In total that is a little over 1 GB of memory, so 16 GB is plenty. The processor is the limit.
To see how many threads yours has, run `nproc`:

- **16**: the command above fits, with room left to use the laptop.
- **8**: use `--ms 600` instead, or play against `maxdamage`, which needs half as much.

If bots have to share threads they still get their full time, but look at fewer positions in it,
so they play a little worse. Keep the laptop plugged in: on battery it slows down, and long runs
make it warm.
