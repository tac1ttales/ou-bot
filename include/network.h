// A small neural network that judges positions, as a second opinion on evaluation.h.
//
// The formula in evaluation.h adds up facts one at a time, so it cannot know that their last
// two Pokemon have no answer to our Dragonite. The network can, because it looks at pairs:
//
//   1. Every Pokemon of ours meets every Pokemon of theirs: who hits how hard, who is faster,
//      who heals. The same few numbers are learned for all pairs, whatever the species, so a
//      few thousand battles teach a lot.
//   2. Each Pokemon sums up its pairs and adds its own state (HP, status, hazards, role).
//   3. Each side sums up its Pokemon and adds the facts from evaluation.h.
//   4. Both sides together give a correction to the formula's opinion.
//
// The damage between all pairs is worked out once per search (Matchups), because it is slow.
#pragma once
#include <array>
#include <memory>
#include <string>

#include "evaluation.h"
#include "game_plan.h"
#include "search.h"

constexpr int kPairInputs = 13, kPairOutputs = 16;
constexpr int kMonFacts = 31, kMonInputs = 2 * kPairOutputs + kMonFacts, kMonOutputs = 32;
// The formula's facts about a whole side.
constexpr int kFirstFact = static_cast<int>(Weight::AttackBoost), kFormulaFacts = static_cast<int>(Weight::Count) - kFirstFact;
constexpr int kSideInputs = 2 * kMonOutputs + kFormulaFacts, kHidden = 32;

// What stays the same during one search: damage between all Pokemon, and what each one can do.
class Matchups {
public:
    Matchups(const Dex& dex, const State& root);

    // Expected damage as a share of the target's full HP, without boosts, burns and screens.
    struct Hit { float physical = 0, special = 0, quickPhysical = 0, quickSpecial = 0; };   // quick: priority moves only
    // The same for one move alone. A Pokemon with a Choice item is stuck with the one it used.
    const Hit& single(int side, int from, int to, bool toTera, int move) const { return singles_[side][from][to][toTera][move]; }
    // tera: 0 as it is without Terastallization, 1 Terastallized
    const Hit& hit(int side, int from, bool fromTera, int to, bool toTera) const { return hits_[side][from][fromTera][to][toTera]; }
    // The part of the facts about a Pokemon that doesn't change.
    const std::array<float, kMonFacts>& facts(int side, int mon) const { return facts_[side][mon]; }
    const GamePlan& plan() const { return plan_; }
    bool heals(int side, int mon) const { return heals_[side][mon]; }

private:
    GamePlan plan_;
    Hit hits_[2][6][2][6][2];
    Hit singles_[2][6][6][2][4];   // [side][from][to][toTera][move], as the attacker is now
    std::array<float, kMonFacts> facts_[2][6];
    bool heals_[2][6];
};

// What matters about one Pokemon when it attacks or is attacked right now.
struct Form {
    float physical = 1, special = 1, takesPhysical = 1, takesSpecial = 1, hp = 0;   // compared with normal
    int speed = 0, lock = -1;              // lock: the only move it can use, -1 = any
    bool tera = false, mayTera = false;
    bool operator==(const Form&) const = default;
};

// Everything the network sees of one position.
struct NetworkInputs {
    Form forms[2][6];                      // not used by the network itself, only to work out the pairs
    bool trickRoom;
    float pairs[2][6][6][kPairInputs];     // side, our Pokemon, their Pokemon
    float mons[2][6][kMonFacts];
    float sides[2][kFormulaFacts];
    bool alive[2][6];
    int active[2];                         // -1 when nobody is in battle
    float lead;                            // the formula's opinion: above 0 when side 0 is ahead
};

// What the network thought of the Pokemon in the position where the search starts. During the
// search most of them sit on the bench and stay as they are, so their part can be used again.
struct NetworkMemory;

class Network {
public:
    // The numbers that training finds. The last row of each table is the constant part.
    struct Table {
        float pair[kPairInputs + 1][kPairOutputs];
        float mon[kMonInputs + 1][kMonOutputs];
        float hidden[2 * kSideInputs + 1][kHidden];
        float out[kHidden];
    };
    static constexpr size_t kNumbers = sizeof(Table) / sizeof(float);

    Table table{};                         // all zeros: exactly the formula
    // The weights it was trained on top of, for every number of living Pokemon: endgames have other
    // ones (SearchOptions::lateWeights).
    void setFormula(const Weights& weights, const Weights* late);
    const Weights& formula(int alive) const { return mixed_[static_cast<size_t>(alive)]; }
    double scale = 90;                     // see evaluate()
    bool knowsLocks = false;               // whether it learned with Form::lock. The first networks did not

    static Network load(const std::string& path);
    void save(const std::string& path, const std::string& comment) const;

    // With a memory, pairs that are the same as there are skipped. With a team judge (mastery.h), the
    // network corrects that judge's opinion instead of the general formula's.
    void look(const Dex& dex, const State& s, const Matchups& matchups, NetworkInputs& in, const NetworkMemory* memory = nullptr, const TeamJudge* team = nullptr) const;
    // How far side 0 is ahead; 0 = even.
    float lead(const NetworkInputs& in, const NetworkMemory* memory = nullptr) const;
    // Estimated chance that side 0 wins, like evaluate() in evaluation.h.
    double evaluate(const Dex& dex, const State& s, const Matchups& matchups, const NetworkMemory* memory = nullptr, const TeamJudge* team = nullptr) const;
    std::shared_ptr<const NetworkMemory> remember(const Dex& dex, const State& s, const Matchups& matchups) const;

private:
    Weights weights_, late_;
    std::array<Weights, 13> mixed_;
};

// For SearchOptions::judgeFor. Null, which means the formula, when there is no network.
JudgeMaker judgeWith(const Dex& dex, std::shared_ptr<const Network> network);

// "off", a file name, or "on": the network that came with the code. Null when off.
std::shared_ptr<const Network> chooseNetwork(const std::string& spec, const std::string& format);
