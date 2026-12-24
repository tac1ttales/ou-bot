// Estimates how carefully an opponent plays, by comparing their choices with what our own
// search thinks of all the choices they had.
//
// The model has one number, the temperature. A player picks an option with a chance that
// grows with its win chance: exp(win chance / temperature). At 0.02 they nearly always take the
// best option. At 0.30 they hardly care. Each choice we see makes some temperatures more
// likely and others less.
//
// Strong players also predict: they pick what is best against the one reply they expect, although
// it is worse against others. That is not a mistake. So each choice has two possible
// explanations, safe or bold, and only what neither explains counts against their skill.
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

#include "play_reader.h"

// Kinds of choices, to notice what a player does more or less often than their skill explains.
// Somebody who stays in too long switches less; somebody impatient terastallizes early.
enum class Kind { Switch, Attack, Status, Gimmick };
constexpr int kKinds = 4;
using Lean = std::array<double, kKinds>;             // 1 = as often as expected, 2 = twice as often

// How often they chose each kind, and how often a player of their skill would have.
struct Habits { std::array<double, kKinds> did{}, expected{}; };

class SkillEstimate {
public:
    static constexpr int kLevels = 7;
    static constexpr std::array<double, kLevels> kTemperatures = {0.01, 0.02, 0.04, 0.08, 0.15, 0.30, 0.60};
    static constexpr int kBoldLevels = 5;            // share of bold predictions
    static constexpr std::array<double, kBoldLevels> kBoldShares = {0.02, 0.1, 0.2, 0.35, 0.5};
    static constexpr size_t kModels = static_cast<size_t>(kLevels * kBoldLevels);
    // Log likelihood of what we saw, for each temperature and in it for each bold share. They are
    // judged together: a strange choice makes either more likely.
    using Evidence = std::array<double, kModels>;

    // One thing they could do, in one possible version of their team.
    struct Option { std::string action, into; bool gimmick = false; double value = 0; Kind kind = Kind::Attack;
        std::vector<double> against = {};            // the value against each of our likely replies
    };
    struct World {
        std::vector<Option> options;
        std::vector<double> replies = {};            // how likely each of our replies is
        std::vector<std::string> guesses = {};       // what we made up for this version, such as an item
    };

    // rating: their ladder rating, 0 when unknown. earlier: evidence from older games.
    void begin(int rating, const Evidence& earlier, int earlierChoices, const Habits& earlierHabits = {});
    // What they could do this turn. Their choice is compared with it once we have seen it.
    void expect(int turn, std::vector<World> worlds);
    void update(const SeenPlay& play);

    double temperature() const;                      // our best estimate
    double comparedToRating() const;                 // our estimate / the one their rating suggested
    double trust() const;                            // 0 to 1: how much to rely on it
    // 0 to 1: how much to expect mistakes. A careful player gets 0, however much we have seen:
    // expecting one certain choice from them makes us easy to surprise.
    double mistakes() const;
    int rating() const { return rating_; }           // on the ladder, 0 = unknown
    int choices() const { return choices_; }         // seen in this game
    double averageLoss() const { return choices_ ? loss_ / choices_ : 0; }   // win chance given away per choice
    const Evidence& evidence() const { return evidence_; }   // of this game
    const Habits& habits() const { return habits_; }         // of this game
    double bold() const;                             // share of bold predictions we expect from them
    Lean lean() const;                               // from this game and the earlier ones
    // What their choices say about our guesses, as log odds: above 0 when they made more sense in
    // versions of the team with it. This is how a surprise set shows before it is revealed.
    const std::map<std::string, double>& clues() const { return clues_; }
    std::string describe() const;

private:
    int rating_ = 0;
    double ratingTemperature_ = 0.04;
    std::array<double, kModels> weights() const;      // how likely each model is by now
    Evidence prior_{}, evidence_{};
    Habits earlierHabits_, habits_;
    int earlierChoices_ = 0, choices_ = 0;
    double loss_ = 0;
    int turn_ = -1;                                  // the turn that waiting_ belongs to
    std::vector<World> waiting_;
    std::map<std::string, double> clues_;
};
