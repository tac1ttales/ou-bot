// Teams that the bot builds for itself when it starts, so nobody has to choose a file.
#pragma once
#include <string>
#include <vector>

#include "teambuilder.h"

struct OwnTeam {
    std::string name;             // "wacky_arcanine"
    std::vector<FullSet> sets;
};

// style: "best" (strong teams, plus a wacky one only when it clearly beats them all), "strong",
// "wacky" or "mix" (half of each). Reads data/meta/<format>, takes about a
// minute, and also saves the teams to `dir` so that you can look at them or use them again.
std::vector<OwnTeam> buildOwnTeams(const Simulator& sim, const std::string& style, int count, uint64_t seed, const std::string& dir);
