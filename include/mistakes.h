// "oubot mistakes": which mistakes do people make, and how often at each rating?
// See docs/human-replays.md.
#pragma once
#include <string>

#include "evaluation.h"
#include "set_predictor.h"
#include "simulator.h"

struct MistakeOptions {
    std::string folder;          // with the .jsonl files of scripts/update_replays.js
    std::string out;             // folder for mistakes.csv
    Weights weights;             // how the search judges positions
    std::string details;         // also save every single choice in this file; empty = don't
    int choices = 20000;         // how many to look at; each takes about 0.05 seconds of one thread
    int threads = 2;
    uint64_t seed = 1;
};

// Lets our search think about positions from replays, knowing only what the player could know.
// The cost of a choice is the win chance of the best choice minus that of the one they made.
// This is our bot's opinion: what it calls a mistake can also be something it doesn't understand.
int measureMistakes(const Simulator& sim, const SetPredictor& sets, const MistakeOptions& options);
