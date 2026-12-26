#pragma once
// Playing around bad luck: critical hits, flinches, misses, burns and unlucky damage rolls.
//
// The search already counts these at their real chances, so its win chances include them. But when two choices
// are equally good, it doesn't matter to the search that one of them can go badly wrong. A person
// would take the safe one: win chances are estimates, and a plan that needs no luck has fewer ways to fail.

#include "influence.h"

// How this turn can go if we choose `choice`, for their likely replies and our guesses at their team, as win
// chances right after it. The same search result always gives the same answer.
struct Dice {
    double usual = 0.5;      // the average over all rolls
    double unlucky = 0.5;    // the average over the worst tenth of the rolls
};
// `result` has to come from a search with askTheirs on.
Dice rollTheDice(const Simulator& sim, const SearchOptions& options, const SearchResult& result, Choice choice);

class LuckGuard : public Influence {
public:
    LuckGuard(const Simulator& sim, SearchOptions options) : sim_(sim), options_(std::move(options)) {}
    std::string name() const override { return "luck"; }
    double nudge(const BattleView& view, const SearchResult& result, const ActionResult& action) override;

private:
    const Simulator& sim_;
    SearchOptions options_;
};
