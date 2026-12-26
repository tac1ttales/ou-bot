# Repository layout

Where things go, so that new files end up in the right place.

```text
.
├── CMakeLists.txt      build definition
├── README.md           front page
├── CHANGELOG.md        what changed in each version
├── include/            public headers
├── src/                the bot's C++ source
├── tests/              automated tests
├── data/               game data the bot needs, one folder per ruleset
├── teams/              OU teams, in Showdown's export format (teams/stall: stall teams to learn from)
├── scripts/            helpers that export data, make test cases and build replays
└── docs/
    ├── ideas.md        every idea we tried, and its result
    ├── roadmap.md      milestones and what "done" means
    ├── devlog/         dated entries on what happened
    ├── decisions/      one file for each big choice, and why
    ├── experiments/    how each result was measured
    └── research/       what other bots do
```

## What stays out of the repository

- Passwords, tokens and Showdown account details. Keep them in a local `.env` file, which `.gitignore` excludes.
- Build output, battle logs, saved games and trained models. Saved games contain opponents' names. An experiment entry says how to recreate them.
- Other projects' code, unless its license allows it and the choice has a decision record. Foul Play's code [always stays out](decisions/0005-keep-foul-play-separate.md).
