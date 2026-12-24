// Guesses what we cannot see: the opponent's items, moves, EVs and Tera types.
// Guesses are drawn from Showdown's Battle Factory sets, filtered by what the
// opponent has already revealed.
#pragma once
#include <string>
#include <unordered_map>
#include <vector>

#include "state.h"

// A fully specified Pokemon.
struct FullSet {
    std::string species;
    std::vector<std::string> moves;
    std::string item, ability, nature = "serious";
    Type tera = Type::None;
    std::array<int, 6> evs{}, ivs{31, 31, 31, 31, 31, 31};
    int level = 100;
};

// Turns a set into the numbers the simulator needs (full HP, no status).
Mon buildMon(const Dex& dex, const FullSet& set);

// What has been observed about one opposing Pokemon.
struct Evidence {
    std::string species;
    std::vector<std::string> moves;
    std::string item;              // empty = unknown
    bool itemGone = false;         // it had an item but lost it
    std::string ability;           // empty = unknown
    Type tera = Type::None;        // set once it has Terastallized
    bool notChoice = false;        // used two different moves without leaving
    bool notBoots = false;         // took hazard damage
    bool notVest = false;          // used a status move
    int minSpeed = 0, maxSpeed = 100000;   // bounds on speed, Choice Scarf included
};

class SetPredictor {
public:
    explicit SetPredictor(const Dex& dex);
    // handPickedOnly leaves out sets assembled from usage statistics, which may not be legal together.
    FullSet sample(const Evidence& seen, Rng& rng, bool handPickedOnly = false) const;
    // Complete random team of Battle Factory OU sets, for test opponents.
    std::vector<FullSet> randomTeam(Rng& rng) const;

private:
    struct Template {
        std::string species;
        int weight = 1;
        std::vector<std::string> items, abilities, natures, pool;
        std::vector<Type> tera;
        std::array<int, 6> evs{}, ivs{};
        std::vector<std::vector<std::string>> slots;
        std::string role;
        bool fromOu = false;
    };
    FullSet draw(const Template& t, const Evidence& seen, Rng& rng) const;
    double fit(const Template& t, const Evidence& seen) const;

    const Dex& dex_;
    std::unordered_map<std::string, std::vector<Template>> templates_;
    std::vector<std::string> ouSpecies_;
};
