// How a feature outside the search takes part in a decision without getting in the way of the
// others. docs/design.md says who decides what. SearchBot asks every influence on every turn.
#pragma once
#include <string>

#include "battle_view.h"
#include "search.h"

class Influence {
public:
    virtual ~Influence() = default;
    virtual std::string name() const = 0;

    // Before the search: how much this turn matters. 1 = normal, 2 = worth twice the time.
    // The time still comes from what easier turns saved; see Pace in pace.h.
    virtual double stakes(const BattleView&) { return 1; }

    // After the search: a small wish about one choice, in win chance, such as 0.01 to keep a move
    // hidden for another turn. All wishes together count for at most kMostNudge, so they can only
    // decide between choices that the search finds about equally good.
    virtual double nudge(const BattleView&, const SearchResult&, const ActionResult&) { return 0; }

    // For influences that learn: what the bot chose, and later how the battle ended (1 = won).
    virtual void decided(const BattleView&, const SearchResult&, const ActionResult&) {}
    virtual void finished(double) {}
};
constexpr double kMostNudge = 0.02;
