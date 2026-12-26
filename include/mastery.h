// What the bot learned from practicing a lot with one particular team.
//
// The weights in evaluation.h are the same for every team, but Pokemon are not equally important:
// a team may fall apart without its only answer to Kingambit. Practice shows which of its own
// Pokemon a team needs, which opposing Pokemon it must get rid of, and which facts about a
// position matter more or less than usual when this team plays.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "evaluation.h"
#include "lessons.h"
#include "playstyle.h"
#include "set_predictor.h"
#include "simulator.h"

struct Mastery {
    std::string name;
    std::vector<std::string> species;             // the team, without formes, sorted
    std::optional<Playstyle> style;               // instead of one team: every team of this playstyle
    long games = 0;                               // practice battles it learned from
    long lessons = 0;                             // turning points of lost battles it learned from
    // Everything is extra: it comes on top of the general weights, so those can improve on their own.
    std::array<double, kWeights> ours{}, theirs{};    // for the facts about our side and their side
    std::map<std::string, TeamJudge::Value> mine, foes;   // for single Pokemon, by species without forme

    // For SearchOptions::team, when side 0 plays this team.
    std::shared_ptr<const TeamJudge> judge(const Dex& dex, const Weights& general) const;
};

// Species of a team without formes, sorted. Two teams with the same six count as the same team.
std::vector<std::string> speciesOf(const Dex& dex, const std::vector<FullSet>& team);

Mastery loadMastery(const std::string& path);     // throws when it cannot be read
void saveMastery(const std::string& path, const Mastery& mastery);
// Every *.txt in the folder; nothing when there is no such folder.
std::vector<Mastery> loadMasteries(const std::string& folder);
// What was learned about exactly this team, or else about its playstyle. Null when neither is there.
const Mastery* findMastery(const Dex& dex, const std::vector<Mastery>& all, const std::vector<FullSet>& team);

// What the judge of a practiced team knows about a position, by name: "ours.stealth_rock",
// "theirs.hp", "mine.kingambit.alive", "foe.greattusk.hp".
std::vector<std::pair<std::string, float>> factsOf(const Dex& dex, const State& s, const Weights& general);

// Adds the lessons from lost battles with this team. Lessons about other teams are ignored.
void correct(Mastery& mastery, const std::vector<LossLesson>& lessons, const Weights& general, double scale);

struct PracticeOptions {
    int games = 4000;             // per round
    int rounds = 2;               // later rounds already play with what was learned
    int threads = 4;
    // With sets, both players must guess the hidden parts of the other team, as in real battles.
    // They then divide their search steps between a few guesses.
    const SetPredictor* sets = nullptr;
    StudyOptions study{3, 16};    // of the lost battles; 0 turns = only learn from who won
    uint64_t seed = 1;
    std::function<void(const std::string&)> say;
    std::function<bool()> stopping;
};

// Plays the team against random teams from the field, which use the general weights, and learns.
// search: weights, scale, exploration, and iterations = steps per choice.
Mastery practiceTeam(const Simulator& sim, const std::string& name, const std::vector<FullSet>& team, const std::vector<std::vector<FullSet>>& field,
                     const SearchOptions& search, const PracticeOptions& options);
// The same with many teams of one playstyle, which take turns. What it learns holds for the others of that style too.
Mastery practiceStyle(const Simulator& sim, Playstyle style, const std::vector<std::vector<FullSet>>& teams, const std::vector<std::vector<FullSet>>& field,
                      const SearchOptions& search, const PracticeOptions& options);

// One battle in the simulator. 1 = `ours` won. Without sets, both sides see everything. The other side always
// uses the general weights; ours does too when mastery is null. Adds our decisions to `moments`,
// and every position to `positions`, unless those are null.
double masteryGame(const Simulator& sim, const std::vector<FullSet>& ours, const std::vector<FullSet>& theirs, const Mastery* mastery, SearchOptions search,
                   uint64_t seed, const SetPredictor* sets = nullptr, std::vector<State>* positions = nullptr, std::vector<Moment>* moments = nullptr);
