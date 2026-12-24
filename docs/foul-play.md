# Playing against Foul Play

[Foul Play](https://github.com/pmariglia/foul-play) is a strong open-source Showdown bot. Its
author reports a peak rating of 1879 on the Gen 9 OU ladder
([write-up](https://pmariglia.github.io/posts/foul-play)). That makes it a far better test than
the scripted bots.

It has a GPL-3.0 licence, and ours should not mix with it. So it stays a separate program in its
own folder, and the two only meet on the local server. Don't copy its code into this project.

## Set it up (once, in Ubuntu)

```
sudo apt install -y git python3-venv
curl https://sh.rustup.rs -sSf | sh       # Rust, which its search engine is written in
source ~/.cargo/env
git clone https://github.com/pmariglia/foul-play.git ~/foul-play
cd ~/foul-play
git checkout 8f541f8                      # the version we tested
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
mkdir -p fp/teams/teams/gen9/sample
cp PATH_TO_OUR_BOT/teams/smogon/*.txt fp/teams/teams/gen9/sample/
```

## Play

With the local server running, in one window:

```
cd ~/foul-play
.venv/bin/python run.py --websocket-uri local --ps-username FoulPlay-1 --bot-mode accept_challenge --pokemon-format gen9ou --team-name gen9/sample --search-time-ms 300 --run-count 10 --log-level INFO
```

And in our bot's folder, in another:

```
./build/oubot challenge --user FoulPlay-1 --team teams/smogon --ms 300 --threads 1 --games 10 --logs logs-foulplay
```

To let it play against our bot nonstop while the bot learns, see [training](training.md#play-other-bots-at-the-same-time).

Foul Play asks Showdown's website for a login ticket and for statistics on popular sets, so it
needs internet. It makes no account and does not touch the ladder.

## How our test differed

We skipped the login ticket, which a local server doesn't need. Smogon's website was blocked on our
test machine, so the usage statistics came from [pkmn/smogon](https://github.com/pkmn/smogon).
Everything else Foul Play downloaded as usual. An earlier test ran without its author's collection
of sets from real replays; we won 23 of 50 there and 20 of 50 with it.

`--search-time-ms` is the time for each guess at our hidden sets. Foul Play looks at two guesses
in a row while it knows little about our active Pokémon, so it
got double time on about a third of its choices in our test.
