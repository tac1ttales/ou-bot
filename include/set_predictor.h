// Guesses what we cannot see: the opponent's items, moves, EVs and Tera types.
// Guesses are drawn from known sets, filtered by what the opponent has already
// revealed. When there are ladder statistics for the format, they decide how
// likely each item, move, Tera type and EV spread is.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "json.h"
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

// Ladder statistics: how often people choose something, from 0 to 1, by id.
using ChoiceShares = std::map<std::string, double, std::less<>>;

// Mixes the Tera types that people used in battles into the ones they build their sets with, see tera_types.h.
void mixTeraTypes(ChoiceShares& built, const std::map<std::string, double>& used);

// What the rest of the team says about one set: how much more often than usual each choice is made.
// 2 = twice as often. A choice that is missing is as common as usual. See frameworks.h.
struct SetHints {
    ChoiceShares items, moves, tera;
    std::vector<double> written;   // the same for each written set, filled in by SetPredictor
};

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
    bool notBalloon = false;       // it came in without showing an Air Balloon
    std::set<std::string> notItems;  // items that would have shown themselves by now, such as Leftovers
    std::set<std::string> notAbilities;   // the same for abilities, such as Neutralizing Gas, and Levitate after a hit by Earthquake
    int minSpeed = 0, maxSpeed = 100000;   // bounds on speed, Choice Scarf included
    std::shared_ptr<const SetHints> hints;     // null = guess without looking at the team
    bool mayHold(const ItemData& item) const;  // whether nothing we saw speaks against it
};

class Legal;

class SetPredictor {
public:
    // useLadder = false ignores the ladder statistics, to compare the two ways of guessing.
    explicit SetPredictor(const Dex& dex, bool useLadder = true);
    // handPickedOnly leaves out sets assembled from usage statistics, which may not be legal together.
    FullSet sample(const Evidence& seen, Rng& rng, bool handPickedOnly = false) const;
    // How often this Pokemon has the move on the ladder, from 0 to 1.
    bool knowsHabits(const std::string& species) const { return ladderFor(species) != nullptr; }    // whether there are statistics about it
    double moveShare(const std::string& species, const std::string& move) const;
    double choiceShare(const std::string& species, const std::string& choice) const;    // "item leftovers", "tera ghost" or "move roost"
    double abilityShare(const std::string& species, const std::string& ability) const;
    // Works out what the hints mean for the sets that somebody wrote down.
    void weighWritten(const std::string& species, SetHints& hints) const;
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
    using Shares = ChoiceShares;
    struct Spread { std::string nature; std::array<int, 6> evs{}; double share = 0; };
    struct Ladder {
        Shares items, abilities, moves, tera;
        std::vector<Spread> spreads;
        std::vector<Template> templates;      // written sets that a player might copy
        std::vector<double> popularity;       // how well each template matches the statistics
    };
    void loadLadder(const std::string& dir);
    FullSet drawFromLadder(const Ladder& ladder, const Evidence& seen, Rng& rng) const;
    const Ladder* ladderFor(const std::string& species) const;

    static Template readTemplate(const Json& j);
    static Template withoutBanned(Template t, const Legal& legal);
    FullSet draw(const Template& t, const Evidence& seen, Rng& rng) const;
    FullSet fitSpeed(const Evidence& seen, const std::function<FullSet()>& drawOne) const;
    double fit(const Template& t, const Evidence& seen) const;
    // Changes the set's training, and only if needed its nature and item, until its speed is possible.
    void matchSpeed(FullSet& set, const Evidence& seen) const;
    // A rough guess for a Pokemon without any known sets, such as one that was unbanned yesterday.
    Template plainTemplate(const std::string& species) const;

    const Dex& dex_;
    std::unordered_map<std::string, std::vector<Template>> templates_;
    std::vector<std::string> ouSpecies_;
    std::unordered_map<std::string, Ladder> ladder_;
    Shares commonMoves_;   // attacks that many different Pokemon use, by how often in total
};
