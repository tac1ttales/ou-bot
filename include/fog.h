// Hidden information in practice battles. Our simulator knows both teams, but a player may not.
#pragma once
#include <array>

#include "set_predictor.h"
#include "state.h"

// What one player has seen of the other team, by slot. A simpler version of BattleView for practice.
class Fog {
public:
    Fog(const Dex& dex, const SetPredictor& sets) : dex_(dex), sets_(sets) {}

    // Call with every choice of the watched side, before it happens.
    void watch(const Side& side, Choice c);
    // The position as it might be: moves we saw, HP and status are real, the rest is a guess. Side 1 is the hidden one.
    State guess(State s, Rng& rng) const;

private:
    const Dex& dex_;
    const SetPredictor& sets_;
    std::array<std::array<bool, 4>, 6> used_{};
};
