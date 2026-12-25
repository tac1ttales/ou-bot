// Counts how frameworks and teammates change what a Pokemon carries, in battles between people.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "frameworks.h"
#include "replay_reader.h"

// One player's team, with everything that their battles with exactly this team showed. Somebody who plays the
// same six all day still counts as one team.
struct ShownTeam {
    long time = 0;                    // of the first battle
    std::string player;
    std::vector<Evidence> pokemon;
};
// Oldest first.
std::vector<ShownTeam> shownTeams(const Dex& dex, const std::vector<std::string>& replayLines, int threads);

class FrameworkLearner {
public:
    static Frameworks learn(const Dex& dex, const SetPredictor& sets, const std::vector<ShownTeam>& teams, int threads);
};

// How good are guesses? For each of these battles we stop at a few turns, guess with what the opponent had seen
// by then, and compare that with what came out later.
struct GuessScore {
    // Chance given to what turned out to be true, and its logarithm (closer to 0 is better).
    struct Part { double chance = 0, logarithm = 0; long count = 0; void add(double p); };
    Part items, moves, tera;
};
constexpr std::array<int, 4> kScoredTurns = {0, 5, 10, 20};      // 0 = team preview
using GuessScores = std::array<GuessScore, kScoredTurns.size()>;
GuessScores scoreGuesses(const Dex& dex, const SetPredictor& sets, const Frameworks* frameworks, const std::vector<std::string>& replayLines, int threads);
