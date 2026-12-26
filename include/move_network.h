// A small neural network that says which choices are worth thinking about first.
//
// The search has time for only so many tries, so it should spend them on good candidates. The
// human guide (human_model.h) suggests what strong players usually do. This network starts as an
// exact copy of that guide. Then it learns from the bot's own long searches where the guide is
// wrong: which choices looked unlikely but turned out to be best, and the other way around.
//
// It scores one choice at a time, from the same numbers as the human guide plus their average
// over all choices ("is this the only safe switch?") and a few facts about the position.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "human_model.h"
#include "search.h"
#include "settings.h"

constexpr int kPositionFacts = 11, kChoiceExtras = 3;
constexpr int kMoveInputs = 2 * kChoiceFeatures + kPositionFacts + kChoiceExtras, kMoveHidden = 32;

// One position, seen from the side that has to choose.
struct MoveQuestion {
    int count = 0;
    std::array<std::array<float, kMoveInputs>, 14> inputs{};
    std::array<float, 14> human{};         // logarithm of the human guide's chance
};

class MoveNetwork {
public:
    // The last row is the constant part.
    struct Table {
        float hidden[kMoveInputs + 1][kMoveHidden];
        float out[kMoveHidden];
    };
    static constexpr size_t kNumbers = sizeof(Table) / sizeof(float);
    Table table{};                         // all zeros: exactly the human guide

    static MoveNetwork load(const std::string& path);
    void save(const std::string& path, const std::string& comment) const;

    static MoveQuestion ask(const Simulator& sim, const HumanModel& people, const State& s, int side, const ChoiceList& choices);
    // The chance that each choice deserves; they add up to 1.
    std::array<float, 14> answer(const MoveQuestion& question) const;
};

// What a long search answered.
struct MoveLesson {
    MoveQuestion question;
    std::array<float, 14> share{};         // the part of its tries that each choice got
    bool heldOut = false;
};

struct MoveMistakes { double network = 0, human = 0, least = 0; };   // see Mistakes in network_trainer.h

// Changes the network so that its answers get closer to the searches'.
MoveMistakes learnMoves(const std::vector<MoveLesson>& lessons, MoveNetwork& net, int passes, double step, int threads, uint64_t seed,
                        const std::function<void(int pass, const MoveMistakes&)>& report);
// How the error changes with every number of the table; adds to `slopes`. Returns the error.
double addMoveSlopes(const MoveNetwork& net, const MoveLesson& lesson, float importance, MoveNetwork::Table& slopes);

// Chooses the guide of the search. what: "human" (human_model.h), "on" (the move network that came
// with the code) or the file of another one. `sim` and `people` must live at least as long as the options.
void chooseGuide(SearchOptions& options, const Simulator& sim, const HumanModel& people, const std::string& what);
