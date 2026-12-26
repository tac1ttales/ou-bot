// Turns a replay (the log of a battle between two people) into positions to learn from.
//
// A replay shows only what a spectator saw, so most of each team is hidden at first. But we have
// the whole battle: a move used in turn 20 was there in turn 1 too. So we read the log twice.
// The first time collects everything that either player ever revealed. The second time stops
// at every turn and builds the position, with those facts and guesses for the rest.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "battle_view.h"

struct ReplayTurn {
    State state;                           // at the start of the turn; side 0 is p1
    int turn = 0;
    std::array<bool, 2> known{};           // did we see what this player chose?
    std::array<Choice, 2> chosen{};        // only when known
    // What this player could know: their own team, and guesses at the other one from what it had
    // shown by then. Here the player is always side 0. Empty unless asked for.
    std::array<std::vector<State>, 2> eyes;
};

struct Replay {
    std::string id;
    long time = 0;                         // when it was uploaded, in seconds since 1970
    std::array<std::string, 2> players;
    std::array<int, 2> ratings{};          // before the battle, 0 = not told
    double result = 0.5;                   // 1 = p1 won
    std::vector<ReplayTurn> turns;
    std::array<SeenPlay, 2> plays;         // everything each player did, turn by turn
};

// The log is one line of the files that scripts/update_replays.js writes. A replay that we
// cannot read reliably (it broke off, or has a Pokemon that disguises itself) has no turns.
Replay readReplay(const Dex& dex, const SetPredictor& sets, const std::string& jsonLine, Rng& rng, int worldsPerPlayer = 0);
// The same from the lines of a battle log, such as those of our own battles. It has no id and no time.
Replay readReplay(const Dex& dex, const SetPredictor& sets, const std::vector<std::string>& lines, Rng& rng, int worldsPerPlayer = 0);

// Both teams of a replay: the six Pokemon of each, with everything that the whole battle showed about
// them. The items are the ones they started with. Empty when we cannot read the replay reliably.
struct ReplayTeams {
    long time = 0;
    std::array<std::string, 2> players;
    std::array<int, 2> ratings{};          // before the battle, 0 = not told
    std::array<std::vector<Evidence>, 2> teams;
};
ReplayTeams readTeams(const Dex& dex, const std::string& jsonLine);

// All lines of all .jsonl files in a folder, oldest battle first.
std::vector<std::string> loadReplayLines(const std::string& folder);
