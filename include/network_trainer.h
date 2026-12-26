// Finds the numbers inside the network (network.h).
//
//   1. Practice: the bot plays itself in our simulator, and both sides have to guess the other's
//      hidden sets. Most choices are quick, but every third one gets several times the usual thinking.
//      From those we keep how good the position was, how often the search tried each choice, and
//      who won in the end. Now and then a move is random, so that positions stay varied.
//   2. Learn: change the network's numbers, a tiny step at a time, so that its quick opinion gets
//      closer to those answers. The search's opinion is better than the network's own, because
//      the search looks ahead, so the network always has something to learn from it.
//   3. Again, now playing and searching with the networks that came out of it.
#pragma once
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "move_network.h"
#include "network.h"
#include "set_predictor.h"
#include "simulator.h"

using Team = std::vector<FullSet>;

// One position to learn from.
struct Example {
    State state;
    float value = 0.5f;           // the search's estimate of side 0's chance to win
    float result = -1;            // 1 when side 0 won, -1 when this position was only looked at, not played on
    uint32_t battle = 0;
};

// What a practice battle teaches.
struct Harvest {
    std::vector<Example> positions;
    std::vector<MoveLesson> choices;
};

struct NetworkPractice {
    double surprise = 0.1;        // share of moves picked at random
    double study = 1 / 3.0;       // share of choices that get more thinking and are kept
    int studySteps = 5000;        // search steps for those
};

// One battle inside the simulator with hidden sets. 1 = the first player won. The search options say
// how each of the two thinks. Adds what it saw to `harvest` unless that is null; then `people` must have
// been loaded, because the move network starts from it.
double hiddenBattle(const Simulator& sim, const SetPredictor& sets, const HumanModel& people, const Team& a, const Team& b, const std::array<SearchOptions, 2>& players,
                    const NetworkPractice& practice, uint32_t battle, uint64_t seed, Harvest* harvest);

struct LearnOptions {
    int passes = 12;              // times to go through all examples
    double trustResult = 0.3;     // how much the winner counts, next to the search's estimate
    double step = 0.002;          // size of the first changes; they get smaller towards the end
    int threads = 4;
    uint64_t seed = 1;
    // For battles in which side 0 plays a team with a judge of its own (mastery.h). May be empty.
    std::function<const TeamJudge*(const Example&)> teamOf;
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
void saveMoveLessons(const std::string& path, const std::vector<MoveLesson>& lessons);
void loadMoveLessons(const std::string& path, std::vector<MoveLesson>& lessons);
