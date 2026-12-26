// Which Tera types people really use.
//
// Smogon's statistics count the Tera type that a set was built with, also when the battle ended
// without it. Replays show the ones that were used. Both say something, so the bot mixes them:
// many battles count for more than the statistics, a few for less.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "framework_learner.h"

// Pokemon -> Tera type -> how many different teams used it, by id.
using TeraCounts = std::map<std::string, std::map<std::string, double>>;

TeraCounts countTeraTypes(const std::vector<ShownTeam>& teams);
void saveTeraCounts(const TeraCounts& counts, const std::string& path);

// How well the types fit battles that nothing was learned from: how often the likeliest type was
// right, and the average surprise. Pokemon without statistics are left out.
struct TeraScore { double right = 0, surprise = 0; int count = 0; };
TeraScore scoreTeraTypes(const std::string& metaFolder, const TeraCounts& learned, const TeraCounts& truth);
