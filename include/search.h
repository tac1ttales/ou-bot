// Monte Carlo tree search for simultaneous moves and hidden information.
//
// Both players choose at the same time, so each tree node keeps separate
// statistics for each side's options and each side picks by its own UCB score
// ("decoupled UCT"). Hidden information is handled by sampling many complete
// worlds that fit what we have seen and adding up the results of a search in each.
#pragma once
#include <functional>
#include <memory>
#include <vector>

#include "evaluation.h"
#include "simulator.h"
#include "skill.h"

// What kind of choice this is for a side. See skill.h.
Kind kindOf(const Dex& dex, const Side& side, Choice choice);

constexpr int kMaxVersions = 8;    // of one player's team in one search

struct Mastery;
class Frameworks;
struct PeopleModels;

constexpr bool kReadDamage = true;     // --damage
constexpr bool kSurprises = true;      // --surprises

// Makes a judge of positions for one sampled world: it gives the chance that side 0 wins.
// team: what the bot learned about the team that side 0 plays, or null.
using JudgeMaker = std::function<std::function<double(const State&)>(const State& world, std::shared_ptr<const TeamJudge> team)>;

struct SearchOptions {
    int milliseconds = 1000;    // total thinking time
    int threads = 2;
    int worldsPerThread = 4;    // sampled opponents' teams per thread
    int iterations = 0;         // per world; when set, replaces the time limit (reproducible)
    double exploration = 0.3;  // UCB constant
    double evalScale = 90;      // see evaluate()
    Weights weights;            // how positions are judged, see evaluation.h
    // Other weights for the end of a battle, when few Pokemon are left. What matters then is different:
    // for example, a living Pokemon is worth more and its item less. Not used when empty.
    std::shared_ptr<const Weights> lateWeights;
    // Judges positions instead of the weights, for example with a neural network. Asked once for
    // every sampled world. One or the other, never both, so that nothing counts twice.
    JudgeMaker judgeFor;
    // Weights and values for the team that side 0 plays, instead of the general ones; see mastery.h.
    // judgeFor gets them too. SearchBot finds it in `masteries` when the bot plays one of those teams.
    std::shared_ptr<const TeamJudge> team;
    std::shared_ptr<const std::vector<Mastery>> masteries;
    // Being hard to read: choices searched at least this often, compared with the best one, and
    // with nearly the same win chance are picked at random. 1 = always the best one.
    double varyShare = 1;
    uint64_t seed = 1;
    // The opponent as a person who makes mistakes: in this share of the tries, their choice now is
    // drawn with chances exp(win chance / temperature). See skill.h.
    double theirCareless = 0, theirTemperature = 0.05;
    Lean theirLean{1, 1, 1, 1};
    // When set, their choice in those tries follows what people of this rating do (human_model.h)
    // together with the win chances, and the temperature is relative to what is usual there.
    std::function<std::vector<double>(const State&, int side, const ChoiceList&, int rating)> people;
    int theirRating = 0;        // 0 = unknown
    // Expecting what people really do now: in this share of the tries, the opponent's choice this turn
    // follows the prediction in expectation.h, together with the win chances. It takes the place of
    // theirCareless.
    std::shared_ptr<const PeopleModels> expectPeople;
    double replyShare = 0;
    // In this share of the tries, they predict one of our likely choices and pick what is best
    // against it, even when it is worse against the rest.
    double theirBold = 0;
    std::shared_ptr<const Frameworks> frameworks;    // lets their whole team decide our guesses at each set; null = off, see frameworks.h
    bool surprises = kSurprises;     // whether we look for reasons when something unexpected happens, and stop repeating what doesn't work, see docs/surprises.md
    bool readDamage = kReadDamage;   // whether our guesses at their sets explain the damage so far, see damage_clues.h
    double followClues = 0;     // how much our guesses at their sets follow their choices
    bool oldHabits = false;  // expect them to do what they did when the same two Pokemon met in earlier battles
    bool askTheirs = false;     // also report what the opponent could do
    // Makes this bot careless in the same way, to have somebody to test against. 0 = off.
    double ownTemperature = 0;
    int ownPerson = 0;          // makes it choose like a person of this rating
    double ownBold = 0;         // makes it predict like that in this share of its choices
    // When set, asked once per world which of its choices the opponent is expected to use now.
    std::function<ChoiceList(const State&, const ChoiceList&, Rng&)> expected;   // empty list = any
    // Hiding our surprises. The search also plays battles in which we have other sets that would look
    // the same to the opponent, and the opponent has to find one answer to all of them. A move that
    // they can't know about then keeps its surprise until it is used. 0 = they know our sets.
    int disguises = 0;                 // how many other versions of our team, at most kMaxVersions - 1
    double truthTries = 0.5;           // share of the tries that is played with our real team
    double truthBelief = 0.25;         // how likely the opponent thinks our real sets are
    std::function<State(const State&, Rng&)> disguise;   // the same position with other sets for us
    // Scouting. Normally each sampled team of theirs gets a search of its own, which plays as if we
    // could see that team. With this many teams in one search, our choice has to be good against all
    // of them until something shows which one it is, so finding out is worth something. 0 = off.
    int scout = 0;
    int scoutTrees = 1;                // how many such searches, one after the other
    double borrow = 8;                 // how much the versions of a team learn from each other, in tries
    // Search by example: guide tells how likely a person is to make each choice of that side
    // (HumanModel), and the search, for both sides, tries likely choices first and more often.
    // guideWeight says how strongly, 0 = off.
    std::function<std::vector<double>(const State&, int side, const ChoiceList&)> guide;
    double guideWeight = 0;
    // Endgames. With at most this many Pokemon left in total, a position is judged half by the weights
    // and half by playing on quickly from it, for playTurns turns or until the battle is over. 0 = off.
    int playOut = 0;
    int playTurns = 10;
    bool planFields = true;            // whether it is ready for every weather and terrain that somebody can bring
    bool planPriority = true;          // whether the long-term plan knows about priority moves
    double playShare = 0.5;            // how much the quick battle counts
    bool leaveCircles = false;         // when ahead, try something else when the battle goes in circles, see circles.h
    std::vector<Choice> rootChoices;   // what the server allows us now; empty = ask the simulator
};

struct ActionResult {
    Choice choice;
    double share = 0;           // fraction of visits, averaged over worlds
    double value = 0.5;         // estimated win chance when choosing it
};

// What the search found out about the opponent in one sampled world.
struct WorldResult {
    State world;
    std::vector<ActionResult> actions;   // the opponent's options now, value = their win chance
    std::vector<ActionResult> ours;      // our options in this world
    std::vector<std::vector<double>> against;   // [their option][our option]: their win chance
};

// The options that a player could expect from the other side. Rare ones are left out: the search
// also tries choices that nobody would make.
constexpr double kPlausible = 0.10;

struct SearchResult {
    std::vector<ActionResult> actions;   // best first
    long iterations = 0;
    int worlds = 0;
    std::vector<WorldResult> theirs;     // only when askTheirs is set
};

using WorldSampler = std::function<State(Rng&)>;

SearchResult search(const Simulator& sim, const WorldSampler& sample, const SearchOptions& options);
