// "oubot learn": learns from battles between people. See docs/human-replays.md.
#pragma once
#include <string>

#include "evaluation.h"
#include "set_predictor.h"
#include "simulator.h"

struct LearnOptions {
    std::string folder;          // with the .jsonl files of scripts/update_replays.js
    std::string out;             // folder for what it learned: human_model.txt, reply_model.txt, habit_model.txt and weights.txt
    std::string known;           // folder with the reply_model.txt that came with the code, to go on from the first time
    std::string idea;            // new weights go here too, for `oubot train` to test; empty = don't
    Weights start;               // where to begin; what the replays can't tell stays as it is
    int rounds = 6;              // how often to go through all choices
    int threads = 2;
    uint64_t seed = 1;
};

// Learns three things: which choices people make, with a quick model (human_model.h) and with a slower
// and better one (reply_model.h) that also gets to know single players (habit_model.h), and from who won, how much each
// fact about a position is worth (evaluation.h). Prints how well both predict the newest
// replays, which it did not learn from.
//
// New numbers only replace old ones when they are better. A model of human choices must
// predict the newest replays better than the saved one. New weights must pass the quiz and the
// exam of `oubot train`.
int learnFromReplays(const Simulator& sim, const SetPredictor& sets, const LearnOptions& options);
