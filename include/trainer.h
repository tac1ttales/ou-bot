// Improves the weights in evaluation.h by playing battles, for as long as you let it run.
//
// One round:
//   1. Practice: the bot plays itself thousands of times inside our own simulator, which is
//      much faster than a server, and notes the features of every position and who won.
//   2. Learn: find weights that would have predicted those winners better.
//   3. Quiz: new weights against old ones in the simulator. Most ideas stop here.
//   4. Exam: new against old on the real Showdown server, with hidden teams and real time.
//      Only a clear win replaces the old weights.
// Meanwhile it can keep playing another bot, such as Foul Play, and learn from those games too.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "evaluation.h"
#include "search.h"
#include "set_predictor.h"
#include "simulator.h"

using Team = std::vector<FullSet>;

// One position from a finished battle.
struct Lesson {
    Features features{};
    float result = 0.5f;          // 1 when side 0 won in the end
    float importance = 1;         // positions from the same battle share one vote
    bool heldOut = false;         // kept aside to check what was learned
};

struct Score {
    int wins = 0, losses = 0, ties = 0;
    int games() const { return wins + losses + ties; }
    double rate() const { return games() ? (wins + 0.5 * ties) / games() : 0.5; }
    void add(double result) { (result == 1 ? wins : result == 0 ? losses : ties)++; }
};

// One battle inside the simulator, both sides seeing everything. 1 = `ours` won.
// thinking: search steps per choice. Adds what it saw to `lessons` unless that is null.
double selfPlay(const Simulator& sim, const Team& ours, const Team& theirs, const Weights& ourWeights, const Weights& theirWeights,
                int thinking, double scale, uint64_t seed, std::vector<Lesson>* lessons);

// Weights that predict the results better, without straying further from `start` than the lessons justify.
Weights learn(const std::vector<Lesson>& lessons, const Weights& start, double scale);
// How wrong the predictions are on held-out lessons; lower is better, 0.693 is a coin flip.
double predictionError(const std::vector<Lesson>& lessons, const Weights& weights, double scale);

enum class Verdict { Undecided, Better, NotBetter };
// Stops an exam as soon as the score is clear, one way or the other.
Verdict judge(const Score& score);

struct TrainOptions {
    std::string host = "localhost";
    int port = 8000;
    int cores = 4;                // processor threads to use
    int milliseconds = 300;       // per choice, in exams and against the rival
    double scale = 90;
    SearchOptions search;         // everything else about how the bot plays in those battles
    int practiceGames = 4000;     // per round
    int quizGames = 2000;
    int examGames = 1000;         // at most
    int rounds = 0;               // 0 = until stopped
    std::string rival;            // account of another bot that accepts challenges; empty = none
    Weights start;                // where to begin when the folder has no progress yet
    std::string shipped;          // the weights that came with the code
    std::string folder;           // where progress is kept
    std::string logs;             // save the battles against the rival there; empty = don't
};

// Returns after the last round, or when `stopping` turns true.
void train(const Simulator& sim, const SetPredictor& sets, const std::vector<Team>& teams, const TrainOptions& options, const std::function<bool()>& stopping);
