// Judges a position: how likely is side 0 to win from here?
//
// Each fact about a side, such as "has a burned attacker", is worth a number of points called
// its weight. The side with more points is ahead. The first weights were picked by hand;
// `oubot train` (trainer.h) improves them from the results of many battles.
#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "state.h"

class GamePlan;

enum class Weight : uint8_t {
    // for every living Pokemon
    Alive, Hp, BurnedAttacker, Burned, Paralyzed, Poisoned, BadlyPoisoned, Asleep, Resting, Frozen, HasItem,
    // for every living Pokemon that is not in battle and would be hurt on entry
    StealthRock, Spikes, ToxicSpikes, StickyWeb,
    // for the Pokemon in battle
    AttackBoost, SpeedBoost, DefenseBoost, SpDefBoost, LoweredEvasion, Substitute, LeechSeed, Confused, SaltCure, Yawn, Encored, Paradox,
    // for the whole side
    Reflect, LightScreen, AuroraVeil, Tailwind, WishComing, HealingWish, FutureSightComing, CanTerastallize,
    // These start at 0. Only training gives them a value.
    ActiveHp, Faster, TypeAdvantage, OutspeedsTeam, LastPokemon, MustReplace, TeamTypeAdvantage, BoostWhenHealthy, BoostWhenFaster,
    // The long-term plan, see game_plan.h. While these and the ones for sacrifices below are 0, no plan is made.
    PlanDuels, PlanAnswers, PlanLateSweep, PlanActiveDuel,
    // Moves of living Pokemon that have no PP left, and those with one or two uses (attacks) or up to three (healing).
    AttackEmpty, AttackLow, HealingEmpty, HealingLow,
    // Giving something up for more, and setting up. Also from the plan. Weak means 35% HP or less.
    PlanFreeEntry, PlanReadySweep, PlanActiveSweep, PlanSetup, WeakOnes, WeakStrike, WeakHeals, WeakHelps, WeakStuck,
    // Strong team styles, in the order of StyleFacts::Fact (style_facts.h explains each). Like the plan, they
    // are worked out once per decision, and not at all while they are 0.
    WeatherGain, WeatherTurns, TerrainGain, TerrainTurns, WeatherReturns, TerrainReturns,
    RegeneratorAlive, RegeneratorHurt, HealerAlive, HealerHurt, HazardsStay, BootsHelp,
    ScreensForSetup, WebHelps,
    // Also from the plan: how many foes one of ours can hold out against by healing.
    PlanHolds, PlanHoldsEasily,
    // For every living Pokemon that a Choice item ties to one move although it needs several, like a wall that was given one with Trick.
    TiedWall,
    Count
};
constexpr size_t kWeights = static_cast<size_t>(Weight::Count);

struct Weights {
    std::array<double, kWeights> points;
    Weights();                                                   // the hand-picked numbers
    double& operator[](Weight w) { return points[static_cast<size_t>(w)]; }
    double operator[](Weight w) const { return points[static_cast<size_t>(w)]; }
    bool operator==(const Weights&) const = default;
    bool usesPlan() const;
    void dropPlan();                                             // back to judging without one
    bool usesSacrifices() const;
    void takeSacrifices(const Weights& from);                    // copies only the numbers from PlanFreeEntry to WeakStuck
    bool usesStyles() const;
    void dropStyles();
};
const char* weightName(size_t index);

// A text file with one "name points" pair per line. Names that are missing from the file keep
// their hand-picked number, so old files still work after new weights are added.
Weights loadWeights(const std::string& path);
void saveWeights(const std::string& path, const Weights& weights, const std::string& comment);

// "hand", a file name, or "learned": the result of your own oubot train if there is one, and
// otherwise what came with the code. format: "gen9ou" and so on.
Weights chooseWeights(const std::string& spec, const std::string& format);

// The weights for the end of a battle that came with the code, or null when this format has none.
std::shared_ptr<const Weights> loadLateWeights(const std::string& format);
// How much the late weights count with this many Pokemon left in total: fully from 6 down, not at all from 9 up.
constexpr double lateShare(int alive) { return alive <= 6 ? 1 : alive >= 9 ? 0 : (9 - alive) / 3.0; }

// Estimated chance that side 0 wins, between 0 and 1. A lead of 100 points, one healthy
// Pokemon, moves the odds more when scale is small.
// plan: made from an earlier position of this battle, or null to judge without one.
double evaluate(const Dex& dex, const State& s, const Weights& weights, double scale, const GamePlan* plan = nullptr);

// How often each weight counts for side 0, minus how often it counts for side 1. The sum of
// weight x feature is the lead in points. Training looks for weights that make it predict the winner.
using Features = std::array<float, kWeights>;
Features featuresOf(const Dex& dex, const State& s, const Weights& weights, const GamePlan* plan = nullptr);

// For a team that the bot has practiced (mastery.h): its own weights for each side, and extra
// points for single Pokemon. Side 0 plays that team.
struct TeamJudge {
    struct Value { double alive = 0, hp = 0; };   // for being alive, and for full HP
    Weights ours, theirs;
    std::array<std::vector<Value>, 2> species;    // [side][number of the species]
};
double evaluate(const Dex& dex, const State& s, const TeamJudge& judge, double scale, const GamePlan* plan = nullptr);
// The facts about each side separately.
std::array<Features, 2> featuresOfSides(const Dex& dex, const State& s, const Weights& weights, const GamePlan* plan = nullptr);

// Each side alone: its points, and how often each weight from AttackBoost on counts. Those are the
// facts about the whole side and its Pokemon in battle.
struct SideSummary {
    double points = 0;
    Features facts{};
};
std::array<SideSummary, 2> summarize(const Dex& dex, const State& s, const Weights& weights, const GamePlan* plan = nullptr);
std::array<SideSummary, 2> summarize(const Dex& dex, const State& s, const TeamJudge& judge, const GamePlan* plan = nullptr);
