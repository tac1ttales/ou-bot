// Monte Carlo tree search for simultaneous moves and hidden information.
//
// Both players choose at the same time, so each tree node keeps separate
// statistics for each side's options and each side picks by its own UCB score
// ("decoupled UCT"). Hidden information is handled by sampling many complete
// worlds that fit what we have seen and adding up the results of a search in each.
#pragma once
#include <functional>
#include <vector>

#include "simulator.h"

// Estimated chance that side 0 wins, between 0 and 1.
// A lead of one full-health Pokemon (100 points) moves the odds more when scale is small.
// teraReserve: points for still being able to Terastallize.
double evaluate(const State& s, double scale = 90, double teraReserve = 45);

struct SearchOptions {
    int milliseconds = 1000;    // total thinking time
    int threads = 2;
    int worldsPerThread = 4;    // sampled opponents' teams per thread
    int iterations = 0;         // per world; when set, replaces the time limit (reproducible)
    double exploration = 0.3;   // UCB constant
    double evalScale = 90;      // see evaluate()
    double teraReserve = 45;    // see evaluate()
    // Being hard to read: choices searched at least this often, compared with the best one, and
    // with nearly the same win chance are picked at random. 1 = always the best one.
    double varyShare = 1;
    uint64_t seed = 1;
    // When set, asked once per world which of its choices the opponent is expected to use now.
    std::function<ChoiceList(const State&, const ChoiceList&, Rng&)> expected;   // empty list = any
    std::vector<Choice> rootChoices;   // what the server allows us now; empty = ask the simulator
};

struct ActionResult {
    Choice choice;
    double share = 0;           // fraction of visits, averaged over worlds
    double value = 0.5;         // estimated win chance when choosing it
};

struct SearchResult {
    std::vector<ActionResult> actions;   // best first
    long iterations = 0;
    int worlds = 0;
};

using WorldSampler = std::function<State(Rng&)>;

SearchResult search(const Simulator& sim, const WorldSampler& sample, const SearchOptions& options);
