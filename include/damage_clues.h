// What a hit says about the opponent's set. A Pokemon that lives through an attack that should
// have knocked it out is bulky; one that hits too hard has a Choice Band or a lot of Attack.
//
// Each hit is kept as a small photo of the battle just before it landed. To judge a guessed set,
// we put it into the photo, ask the damage formula what the attack would do, and compare that
// with what really happened. See docs/damage-clues.md.
#pragma once
#include <memory>
#include <optional>
#include <string>

#include "damage.h"
#include "set_predictor.h"
#include "state.h"

// The photo of the battle that a clue belongs to.
struct ClueScene {
    // Side 0 is us, known exactly. Of their active Pokemon only HP, status, types and the like are real.
    std::shared_ptr<const State> before;
    std::string species;                // their forme at that moment
    std::optional<std::string> item;    // what it held then, if we know; "" = nothing
    double hp = 1;                      // its share of HP then
    int stay = 0;                       // which of their Pokemon's stays on the field it is from, counted from 1
    bool newTypes = false;              // its types had been changed, so the photo has them

    // Puts a guessed set on their Pokemon in a copy of the photo. False when we don't know the species.
    bool dress(const Dex& dex, const FullSet& guess, State& photo) const;
};

struct DamageClue : ClueScene {
    bool theyHit = false;               // they attacked us, otherwise we attacked them
    int move = -1;
    int hit = 1;                        // which hit of a multi-hit move
    bool crit = false, movedLast = false;
    double least = 0, most = 0;         // damage as a share of the target's full HP

    // How well a guessed set explains this hit, from almost 0 to about 1.
    double chance(const Dex& dex, const FullSet& guess) const;
    // The damage that we expect against a guessed set, as a share of the target's full HP.
    double expected(const Dex& dex, const FullSet& guess) const;

private:
    std::optional<std::pair<DamageResult, double>> work(const Dex& dex, const FullSet& guess) const;    // and the target's full HP
};

// Moves whose damage depends on things the photo doesn't show, such as earlier damage this turn.
bool damageIsClear(const MoveData& move);
