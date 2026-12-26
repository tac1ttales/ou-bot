#pragma once
// Notices when a battle goes in circles: the same Pokemon in battle, the same HP, and nothing has
// changed since the last time. The search looks forward and never sees that it has been here before, so two
// bots can switch back and forth until Showdown calls a tie at turn 1,000.

#include <map>
#include <string>

#include "battle_view.h"

class Circles {
public:
    // Call once per choice. How often this exact position has come up before in this battle.
    int visit(const BattleView& view);
    // Whether to try something else than `usual`: only when it is a switch, we have been here often enough, and we
    // are ahead. Whoever is behind is happy with a tie.
    static bool stuck(int before, const ActionResult& usual);
    // What to try: anything else at first, and later only moves, because other switches can go in circles too.
    static bool insteadOf(int before, Choice usual, Choice other);
    // Whether `other` is good enough. The longer it goes on, the more we give up to get out of it,
    // but never so much that the tie would be better.
    static bool worthIt(int before, const ActionResult& usual, const ActionResult& other);

private:
    std::map<std::string, int> visits_;
    int turn_ = 0;
};
