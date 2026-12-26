// What does the opponent's whole team tell us about one Pokemon's hidden set?
//
// Good teams follow a framework: a plan that the six Pokemon carry out together. On a Sticky Web
// team the first Pokemon only has to set the web and may then faint, so it often carries a berry or
// an item for that one job. The same Pokemon on another team carries something else.
//
// We recognize frameworks from the six species, and again every turn from everything shown since.
// How they change the sets was counted in battles between people; see framework_learner.h.
#pragma once
#include <array>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "playstyle.h"

// Ideas that a team is built around, next to its playstyle. A team can have several of them. For one
// Pokemon with Sticky Web is enough, others need several, such as two with Regenerator. They are
// numbered after the playstyles, and have the same names as the themes in themes.h. Those are for teams
// whose sets we know, these are guessed from the little that the opponent has shown.
enum class Plan {
    StickyWeb, Screens, AuroraVeil, Spikes, HazardStack, Regenerator, Wish, WishRegenerator, Paralysis, Toxic, Hex, Boots, FatCore,
    ElectricTerrain, GrassyTerrain, MistyTerrain, PsychicTerrain, Pivots, KnockOff, Setup, Trapping, FutureSight, Tailwind, Passing
};
constexpr int kPlans = 24;
constexpr int kFrameworks = kPlaystyles + kPlans;
const char* frameworkId(int framework);       // "stickyweb", for files
const char* frameworkName(int framework);     // "Sticky Web"

// How likely each framework is, from 0 to 1. The playstyles add up to 1, the plans don't.
using FrameworkChances = std::array<double, kFrameworks>;

// "hyper offense 83%, Sticky Web 99%": the likely ones, for people to read.
std::string describe(const FrameworkChances& chances);

// Facts and choices are written as text: "mate glimmora", "move endure", "item custapberry",
// "tera ghost". A lift says how much more often a choice is made when the fact is true, as a
// logarithm: 0 = no difference, 0.69 = twice as often, -0.69 = half as often.
using Lifts = std::vector<std::pair<int, float>>;           // number of the choice, lift

struct SpeciesHabits {
    std::unordered_map<std::string, Lifts> known;           // mates, and its own moves, item and Tera type
    std::array<Lifts, kFrameworks> with, without;           // on teams with this framework, and on others
};

class Frameworks {
public:
    // The file is data/meta/<format>/frameworks.txt.
    Frameworks(const Dex& dex, const SetPredictor& sets, const std::string& path);
    Frameworks(const Dex& dex, const SetPredictor& sets);   // knows no habits yet, for the learner

    FrameworkChances recognize(const std::vector<Evidence>& team) const;
    // Gives every Pokemon of the team its hints. The guesses that follow use them.
    FrameworkChances study(std::vector<Evidence*> team) const;

    // The clearest differences that a framework makes, for people to read. `usage` says how popular
    // each Pokemon is, so that common ones come first.
    struct Change { std::string species, choice; double without = 0, with = 0; };    // shares from 0 to 1
    std::vector<Change> changes(int framework, const std::map<std::string, double>& usage) const;

    void save(const std::string& path) const;
    int species() const { return static_cast<int>(habits_.size()); }

    // How much to trust each kind of fact. Facts overlap: a team with a weather setter also has
    // the Pokemon that profit from it. Counting both in full would exaggerate.
    double mates = 0.5, own = 0.6, frameworks = 0.4;

private:
    friend class FrameworkLearner;
    int choiceNumber(const std::string& choice);
    struct Part;                                            // something that a plan needs, see frameworks.cpp
    struct PlanInfo;
    static const std::vector<PlanInfo>& plans();
    double hasPart(const Evidence& seen, const Part& part) const;
    friend const char* frameworkId(int framework);
    friend const char* frameworkName(int framework);

    const Dex& dex_;
    const SetPredictor& sets_;
    StyleReader reader_;
    std::vector<std::string> choices_;                      // by number
    std::unordered_map<std::string, int> numbers_;
    std::unordered_map<std::string, SpeciesHabits> habits_;
};

// The forme that a Pokemon had at the start of the battle, such as Palafin for Palafin-Hero.
std::string startingForme(const Dex& dex, const std::string& id);

// Null when the file does not exist, as for a format without saved battles.
std::shared_ptr<const Frameworks> loadFrameworks(const Dex& dex, const SetPredictor& sets, const std::string& dataDir = "data");
