#include "circles.h"

#include <algorithm>
#include <cmath>

constexpr int kPatience = 10;
constexpr double kTie = 0.5;

// Everything that both players can see, except for what only counts down.
static std::string describe(const BattleView& view) {
    std::string out;
    for (int i = 0; i < 2; i++) {
        const SideView& side = view.side(i);
        out += std::to_string(side.active) + ":";
        for (const SeenMon& mon : side.mons)
            out += std::to_string(std::lround(mon.fainted ? 0 : 100 * mon.hp)) + "/" + std::to_string(static_cast<int>(mon.status)) + "/" + std::to_string(mon.terastallized) + (mon.seen.itemGone ? "-," : ",");
        const Side& live = side.live;
        for (const auto stages : live.boosts) out += std::to_string(stages) + " ";
        for (const int x : {static_cast<int>(live.stealthRock), static_cast<int>(live.spikes), static_cast<int>(live.toxicSpikes), static_cast<int>(live.stickyWeb), static_cast<int>(live.reflect > 0),
                            static_cast<int>(live.lightScreen > 0), static_cast<int>(live.auroraVeil > 0), static_cast<int>(live.subHp)})
            out += std::to_string(x) + ".";
        out += "|";
    }
    return out;
}

int Circles::visit(const BattleView& view) {
    if (view.turn() < turn_) visits_.clear();   // a new battle
    turn_ = view.turn();
    return visits_[describe(view)]++;
}

// A move uses up PP, so repeating one (Rest, for example) ends by itself. Switching can go on forever.
bool Circles::stuck(int before, const ActionResult& usual) {
    return usual.choice.isSwitch() && before >= kPatience && usual.value > kTie;
}

bool Circles::insteadOf(int before, Choice usual, Choice other) {
    return other != usual && (before < 2 * kPatience || !other.isSwitch());
}

bool Circles::worthIt(int before, const ActionResult& usual, const ActionResult& other) {
    return other.value > kTie && other.value > usual.value - 0.01 * (before - kPatience + 1);
}
