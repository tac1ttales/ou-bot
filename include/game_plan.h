// Thinking about the whole battle: who can win it late, and what stands in the way?
//
// The search only looks a few turns ahead. A game plan compares every Pokemon of one side with every
// Pokemon of the other once, before the search. After that, any position the search reaches can
// be asked long-term questions, such as "could my Kingambit beat everything they have left?".
// Losing the Pokemon that answers a threat, or trading off the one that blocks a sweep, then
// changes the judgement of a position long before it decides the battle.
#pragma once
#include <array>
#include <string>

#include "damage.h"
#include "evaluation.h"

class GamePlan {
public:
    // Compares the two teams as they are in this position. Takes well under a millisecond.
    // priority: whether a slower Pokemon can finish a duel with a move that goes first, such as Bullet Punch.
    GamePlan(const Dex& dex, const State& start, bool priority = true);

    // The long-term facts about a position from the same battle, one per side.
    struct Facts {
        double duels = 0;       // average HP left after winning one-on-one, over every pairing; a loss counts 0
        double answers = 0;     // the same for our best answer to each foe
        double sweep = 0;       // the most any one of ours could do alone against all foes in a row, 1 = beat them all
        double activeDuel = 0;  // HP left if the two in battle now fight it out
        int sweeper = -1;       // who that one is
    };
    std::array<Facts, 2> look(const State& s) const;

    // One line for the battle log: who should win this late, and what is in the way.
    std::string describe(const State& s, int side) const;

private:
    enum Kind { kPhysical, kSpecial };
    struct Fighter {
        int16_t species = -1;                   // as it was at the start
        bool terastallized = false;
        Status status = Status::None;
        std::array<float, 2> speed{};           // by form, without boosts, paralysis and Tailwind
        int8_t startForm = 0;                   // the form that the prepared numbers are for
        float recovery = 0;                     // share of its HP that its item gives back per turn. Healing
                                                // moves don't count: they cost the turn it needs to attack
        bool burnHurts = true, poisonHurts = true;
        std::array<float, 2> setupAttack{1, 1}; // what its best boosting move multiplies
        float setupSpeed = 1;
        bool canSetUp = false;
    };
    // One number for each Pokemon of a side. Next to each other in memory, so that the processor can
    // calculate with several at once.
    using Six = std::array<float, 6>;
    // What the position adds to the fighters of a side: HP, boosts and status.
    struct Shape {
        Six hp{}, alive{}, speed{}, wear{};     // alive: 1 or 0. wear: HP lost per turn to poison and the like
        std::array<Six, 2> attack{}, defense{}; // by kind. defense: what incoming damage is multiplied with
        std::array<int, 6> form{};
        std::array<bool, 6> changed{};          // since the start, so that prepared numbers no longer fit
        bool anyChanged = false;
        int count = 0;
    };

    // Form 1 is after using the gimmick. Mega Evolution costs nothing, so whoever can still do it
    // counts as if it already had.
    // [used its gimmick since][target used its gimmick since][kind][target]
    using Damage = std::array<std::array<std::array<Six, 2>, 2>, 2>;

    Shape shapeOf(const State& s, int side) const;
    // What a fighter takes from each foe per turn, as a share of the foe's full HP.
    Six damagePerTurn(int side, int slot, const Shape& me, const Shape& them, const std::array<float, 2>& boost) const;

    // Fills rows [ours][theirs]. Takes the prepared numbers where nothing changed.
    void damageTable(int side, const Shape& me, const Shape& them, std::array<Six, 6>& out) const;
    // The row of a fighter that uses its boosting move first.
    Six afterSetup(int side, int slot, const Shape& me, const Shape& them) const;
    // What the best move with priority takes from each foe. All 0 without such a move.
    Six quickDamage(int side, int slot, const Shape& me, const Shape& them, const std::array<float, 2>& boost) const;

    const Dex& dex_;
    std::array<std::array<Fighter, 6>, 2> fighters_{};
    // Usual damage per turn of the best move, before boosts:
    // [attacking side][attacker], and then see Damage
    std::array<std::array<Damage, 6>, 2> damage_{};
    std::array<std::array<Damage, 6>, 2> quick_{};     // the same for moves with priority
    std::array<std::array<bool, 6>, 2> hasQuick_{};
    bool anyQuick_ = false;
    // Prepared for the position at the start, without boosts: [side][ours][theirs]
    std::array<std::array<Six, 6>, 2> prepared_{}, preparedSetup_{};
};
