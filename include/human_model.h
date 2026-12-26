// Predicts what a person would do in a position, learned from replays (docs/human-replays.md).
//
// Every choice gets a few numbers that describe it ("does it knock out?", "is the Pokemon we
// switch to safe?"). Each number has a weight, learned from what people really did. The weighted
// sum is the choice's score, and a higher score means a higher chance of being picked. Each
// weight has a second part that grows with the player's rating, because strong and weak
// players choose differently.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "simulator.h"

// The numbers that describe a choice. The names are also used in the weights file.
#define OUBOT_CHOICE_FEATURES(X) \
    /* attacking */ \
    X(damage) X(knocksOut) X(knocksOutFirst) X(bestDamage) X(noEffect) X(inaccurate) X(priority) X(priorityWhenSlower) \
    X(recoil) X(knockOffItem) X(attackDrops) \
    /* other moves */ \
    X(status) X(statusThreatened) X(setsHazard) X(hazardAlreadyUp) X(clearsHazards) X(nothingToClear) X(heals) X(healsMissing) \
    X(boosts) X(boostsThreatened) X(boostsAgain) X(inflictsStatus) X(statusWasted) X(protects) X(protectsAgain) X(screens) \
    X(pivots) X(pivotsWhenBehind) X(sameMoveAgain) X(sameMoveWorked) \
    /* Terastallizing, or Mega Evolving in Champions */ \
    X(tera) X(teraKnocksOut) X(teraSaves) X(teraLate) \
    /* switching */ \
    X(switches) X(leavesDanger) X(leavesThreatening) X(leavesUseless) X(leavesBoosts) X(leavesDrops) X(leavesTrouble) X(justCameIn) \
    X(takesDamage) X(diesOnEntry) X(takesLastMove) X(hitsBack) X(isFaster) X(entryHazards) X(targetHealth)

enum ChoiceFeature {
#define X(name) CF_##name,
    OUBOT_CHOICE_FEATURES(X)
#undef X
    kChoiceFeatures
};
extern const char* const kChoiceFeatureNames[kChoiceFeatures];
using ChoiceVector = std::array<float, kChoiceFeatures>;

// More about Terastallizing (or Mega Evolving) together with a move. A choice that doesn't do it has only zeros.
// These are apart from the numbers above because other models, and saved games, depend on that list.
#define OUBOT_TERA_FEATURES(X) \
    X(safer)            /* how much less of its HP the other one's best hit takes, negative = more */ \
    X(stronger)         /* how much more of the target's HP this move takes, negative = less */ \
    X(stillDies)        /* the best hit knocks it out all the same */ \
    X(raises)           /* together with a move that raises its own stats */ \
    X(raisesSafer)      /* the same, when it also gets safer */ \
    X(otherStatusMove) \
    X(afterBoosts)      /* its stats were raised before */ \
    X(healthy)          /* its HP, from 0 to 1 */ \
    X(lastPokemon)      /* nobody left to save it for */ \
    X(otherHasUsed)     /* the other player has no Terastallization left */ \
    X(justCame)         /* this is its first full turn on the field */

enum TeraFeature {
#define X(name) TF_##name,
    OUBOT_TERA_FEATURES(X)
#undef X
    kTeraFeatures
};
extern const char* const kTeraFeatureNames[kTeraFeatures];
using TeraVector = std::array<float, kTeraFeatures>;
struct TeraFacts {
    int species = -1;                   // who could Terastallize, -1 = nobody can now
    std::vector<TeraVector> choices;    // one for each choice, in the same order
};

// Describes every choice in the list, for the player on that side.
std::vector<ChoiceVector> describeChoices(const Simulator& sim, const State& s, int side, const ChoiceList& choices, TeraFacts* tera = nullptr);

// The move of every choice: index into Dex, -1 for anything else.
std::vector<int> movesOf(const State& s, int side, const ChoiceList& choices);

// The best prediction of a person mixes two things: what people usually do in such a position
// (HumanModel::chances), and how good each choice really is (the win chance our search gives it).
// The stronger the player, the more the second one counts. The temperature says how much, as in
// skill.h: a careful player has a low one. Returns weights, which add up to 1.
//
// Measured on 4,716 choices from battles that nothing was learned from: the mix names the choice
// 45% of the time, usual behaviour alone 42%, the search alone 39%.
std::vector<double> personChances(const std::vector<double>& usual, const std::vector<double>& winChances, double temperature);
double usualTemperature(int rating);      // measured on the same battles; 0 = unknown rating

class HumanModel {
public:
    static constexpr int kTypicalRating = 1500;     // used when we don't know the rating

    void load(const Dex& dex, const std::string& file);             // throws when it cannot be read
    void save(const Dex& dex, const std::string& file, const std::string& note) const;

    // The chance of each choice, in the same order. They add up to 1.
    std::vector<double> chances(const Simulator& sim, const State& s, int side, const ChoiceList& choices, int rating) const;
    // moves: the move of each choice (index into Dex), -1 for a switch.
    std::vector<double> chances(const std::vector<ChoiceVector>& described, const std::vector<int>& moves, int rating, const TeraFacts* tera = nullptr) const;

    static double ratingFactor(int rating);         // 0 for typical, 1 for 300 points more

    std::array<double, kChoiceFeatures> weights{}, ratingWeights{};
    // Some moves are more popular than their numbers explain. {weight, rating weight} by move.
    std::vector<std::array<double, 2>> moveWeights;
    // What the numbers of TeraFacts are worth, and how much rather than others each Pokemon Terastallizes: people
    // save it for Garganacl, and hardly ever use it on Great Tusk. {weight, rating weight}, the second list by species.
    std::array<std::array<double, 2>, kTeraFeatures> teraWeights{};
    std::vector<std::array<double, 2>> teraSpecies;
};
