// What a move did besides its damage, and what that says about the opponent's set.
//
// Nuzzle always paralyzes. If it didn't, something stopped it, such as a Covert Cloak. To find out what,
// we play the same move many times in our simulator, each time with another guess at their set, and
// see which guesses lead to what really happened. See docs/surprises.md.
#pragma once
#include <map>
#include <memory>
#include <utility>

#include "damage_clues.h"
#include "simulator.h"

// Everything that changed between just before and just after a move.
struct Outcome {
    bool userFainted = false, targetFainted = false;
    bool damaged = false;                 // the target lost HP
    bool userHurt = false;                // the user lost HP: Life Orb, Rocky Helmet, recoil
    bool userItemGone = false, targetItemGone = false;
    Status userStatus = Status::None, targetStatus = Status::None;    // only a new one
    uint64_t userVols = 0, targetVols = 0;                            // only new ones
    Boosts userBoosts{}, targetBoosts{};
    bool operator==(const Outcome&) const = default;
    // Whether the target got more than damage from it.
    bool affectsTarget() const { return targetStatus != Status::None || targetVols || targetBoosts != Boosts{}; }
};
Outcome outcomeOf(const State& before, const State& after, int user, bool drains);

// Moves that we can compare like this. The others depend on things that the messages don't tell.
bool outcomeIsClear(const MoveData& move);

struct OutcomeClue : ClueScene {
    bool theyMoved = false;               // they used the move, otherwise we did
    int move = -1;
    bool movedLast = false;
    Outcome seen;
    int turn = 0;

    struct Expected {
        double chance = 1;                // of exactly what we saw
        double affects = 0, damages = 0;  // chances that the target gets more than damage, and that it gets damage
        bool useful = false;              // false = this set says nothing about the clue
    };
    Expected expect(const Simulator& sim, const FullSet& guess) const;
    // The same event, if it was another Pokemon all along; see disguise.cpp.
    OutcomeClue about(const std::string& other, const std::optional<std::string>& itsItem) const {
        OutcomeClue out = *this;
        out.species = other;
        out.item = itsItem;
        out.known_.clear();
        return out;
    }

private:
    // What we worked out before, by item and ability. Nothing else about a set matters much here.
    mutable std::map<std::pair<std::string, std::string>, Expected> known_;
};
