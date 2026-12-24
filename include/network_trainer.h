// Finds the numbers inside the network (network.h).
//
//   1. Practice: the bot plays itself in our simulator. Now and then it makes a random move, so
//      that it also sees positions that good players avoid. For every position we keep what the
//      search thought of it, and who won in the end.
//   2. Learn: change the network's numbers, a tiny step at a time, so that its quick opinion gets
//      closer to those answers. The search's opinion is better than the network's own, because
//      the search looks ahead, so the network always has something to learn from it.
//   3. Duel: the bot with the new network against the bot without it, with the same thinking
//      time for both. The network is slower, so it has to be worth that.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "network.h"
#include "set_predictor.h"
#include "simulator.h"

using Team = std::vector<FullSet>;

// How a player in a practice battle judges positions, and how long it thinks.
struct Player {
    Weights weights;
    std::shared_ptr<const Network> network;   // null = the formula
    int iterations = 1000;                    // search steps per choice, or
    double exploration = 0.3;                 // see search.h
    int milliseconds = 0;                     // when above 0: thinking time instead
};

// One position to learn from.
struct Example {
    State state;
    float value = 0.5f;           // the search's estimate of side 0's chance to win
    float result = -1;            // 1 when side 0 won, -1 when this position was only looked at, not played on
    uint32_t battle = 0;
};

// One battle inside the simulator, both sides seeing everything. 1 = `first` won.
// surprise: share of moves picked at random. Adds what it saw to `examples` unless that is null.
double duelBattle(const Simulator& sim, const Team& a, const Team& b, const Player& first, const Player& second,
                      double surprise, uint32_t battle, uint64_t seed, std::vector<Example>* examples);

struct LearnOptions {
    int passes = 12;              // times to go through all examples
    double trustResult = 0.3;     // how much the winner counts, next to the search's estimate
    double step = 0.002;          // size of the first changes; they get smaller towards the end
    int threads = 4;
    uint64_t seed = 1;
};

// How far predictions are from the answers on battles that were kept aside; lower is better.
// least: what somebody who knows all answers would still have, because an answer is only a chance.
struct Mistakes { double network = 0, formula = 0, least = 0; };

// Improves `net`. Every tenth battle is kept aside to check what was learned.
Mistakes learnNetwork(const Dex& dex, const std::vector<Example>& examples, Network& net, const LearnOptions& options,
                      const std::function<void(int pass, const Mistakes&)>& report);

// Adds the slope of every number to `slopes`: how the error changes when that number grows.
// error = importance x cross-entropy against `answer`. Returns the network's win chance.
double addSlopes(const Network& net, const NetworkInputs& in, float answer, float importance, Network::Table& slopes);

void saveExamples(const std::string& path, const std::vector<Example>& examples);
void loadExamples(const std::string& path, std::vector<Example>& examples);   // adds to the list
