// Predicts what the opponent will do this turn: stay in and use which move, or switch to whom.
//
// HumanModel (human_model.h) does the same with one weight per number, which is quick enough to ask
// thousands of times during a search. This one is only asked about the choice that the opponent has
// to make right now, so it may be slower and know more:
//
//   - who is on the field. People know that Gholdengo runs from Great Tusk without calculating it.
//   - what both players did earlier in this battle: how often this player switches, whom they sent
//     in against the same Pokemon last time, which of our moves they have seen.
//   - it is a small neural network, so it can learn "if this AND that", not only sums.
//
// How well it works, and how it learns: docs/predicting-opponents.md.
#pragma once
#include <string>
#include <vector>

#include "human_model.h"
#include "play_reader.h"

// What happened before this turn, for the player whose choice we predict and for the other one.
struct Past {
    const SeenPlay* own = nullptr;
    const SeenPlay* other = nullptr;
    int turn = 0;                          // only what happened before this turn counts
};

class ReplyModel {
public:
    static constexpr int kHidden = 192, kSecond = 64;    // how many cells each layer has
    static constexpr int kOptionExtras = 16;             // numbers about one choice, on top of HumanModel's
    static constexpr int kSituation = 40;                // numbers about the position, the same for every choice
    static constexpr int kOption = kChoiceFeatures + kOptionExtras;

    // Everything the network sees about one decision.
    struct Question {
        std::array<float, kSituation> situation{};
        int own = -1, other = -1;                        // species on the field
        struct Option {
            std::array<float, kOption> facts{};
            int species = -1, move = -1;                 // whom they switch to, or which move they use
        };
        std::vector<Option> options;
    };
    static Question describe(const Simulator& sim, const State& s, int side, const ChoiceList& choices, const Past& past, int rating);

    void load(const Dex& dex, const std::string& file);                 // throws when it cannot be read
    void save(const Dex& dex, const std::string& file, const std::string& note) const;

    // The chance of each choice, in the same order. They add up to 1.
    std::vector<double> chances(const Question& question) const;
    std::vector<double> chances(const Simulator& sim, const State& s, int side, const ChoiceList& choices, const Past& past, int rating) const {
        return chances(describe(sim, s, side, choices, past, rating));
    }

    // All numbers of the network in one list, which makes learning simple. Where each part begins:
    struct Layout {
        size_t option, situation, own, other, species, move, second, secondBias, out, size;
        int speciesCount, moveCount;
    };
    static Layout layoutFor(const Dex& dex);
    void reset(const Dex& dex, uint64_t seed);                          // small random numbers, to start learning

    // Adds the slope of every number to `slopes`: how the surprise about what was picked changes when
    // that number grows. Returns the surprise, -log(chance of what was picked).
    double learnFrom(const Question& question, int picked, std::vector<float>& slopes) const;

    std::vector<float> numbers;
    Layout at{};

private:
    struct Work;                                                        // the values inside the network
    void run(const Question& question, Work& work) const;
};
