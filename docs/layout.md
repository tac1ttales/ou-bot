# Repository layout

This is the planned layout. Folders appear when there is something real to put in them.

```text
.
├── CMakeLists.txt      build definition
├── README.md           front page
├── CHANGELOG.md        what changed in each version
├── include/            public headers
├── src/                the bot's C++ source
├── tests/              automated tests
├── data/               game data the bot needs, exported from Showdown
├── teams/              OU teams, in Showdown's export format
├── scripts/            helpers, such as starting a local server or running a batch
└── docs/
    ├── roadmap.md      milestones and what "done" means
    ├── devlog/         dated entries on what happened
    ├── decisions/      one file for each big choice, and why
    ├── experiments/    how each result was measured
    └── research/       what other bots do
```

## What stays out of the repository

- Passwords, tokens and Showdown account details. Keep them in a local `.env` file, which `.gitignore` excludes.
- Build output, battle logs and trained models. An experiment entry says how to recreate them.
- Other projects' code, unless its license allows it and the choice has a decision record.
