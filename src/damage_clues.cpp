#include "damage_clues.h"

#include <algorithm>
#include <cmath>

#include "damage.h"

// Real players train their Pokemon in more ways than our lists contain. A set that misses the
// damage by a little is therefore still a decent guess, and one that misses by a lot is not.
constexpr double kNearMiss = 0.03;      // how far off is "a little", as a share of the damage
constexpr double kNearShare = 0.25;     // what a near miss counts compared with a hit
constexpr double kNeverZero = 0.0002;   // something we don't model may have happened

bool damageIsClear(const MoveData& move) {
    if (!move.damaging()) return false;
    switch (move.special) {
        case Special::avalanche: case Special::payback: case Special::assurance: case Special::boltbeak: case Special::fishiousrend:
        case Special::temperflare: case Special::stompingtantrum: case Special::counter: case Special::mirrorcoat: case Special::endeavor:
        case Special::superfang: case Special::naturesmadness: case Special::ruination: case Special::finalgambit:
            return false;
        default: return move.id != "metalburst" && move.id != "comeuppance" && move.id != "beatup" && move.id != "ficklebeam";
    }
}

bool ClueScene::dress(const Dex& dex, const FullSet& guess, State& photo) const {
    FullSet then = guess;
    then.species = species;
    if (item) then.item = *item;
    const int index = dex.speciesIndex(species);
    if (index < 0) return false;
    // Another forme often has another ability, as after a Mega Evolution.
    const auto& abilities = dex.species(index).abilities;
    if (guess.species != species && !abilities.empty() && std::find(abilities.begin(), abilities.end(), then.ability) == abilities.end()) then.ability = abilities[0];

    Side& theirs = photo.sides[1];
    const Mon seen = theirs.mon();
    Mon mon = buildMon(dex, then);
    mon.hp = static_cast<int16_t>(std::max(1.0, std::round(hp * mon.maxhp)));
    mon.status = seen.status;
    mon.terastallized = seen.terastallized;
    mon.timesHit = seen.timesHit;
    if (newTypes) for (int i = 0; i < 2; i++) mon.types[i] = seen.types[i];
    theirs.mon() = mon;
    return true;
}

std::optional<std::pair<DamageResult, double>> DamageClue::work(const Dex& dex, const FullSet& guess) const {
    State s = *before;
    if (!dress(dex, guess, s)) return std::nullopt;
    HitContext context;
    context.crit = crit;
    context.hit = hit;
    context.fullHpAtStart = hit == 1;
    context.attackerMovesLast = movedLast;
    return std::pair{calcDamage(dex, s, theyHit ? 1 : 0, dex.move(move), context), double(s.sides[theyHit ? 0 : 1].mon().maxhp)};
}

double DamageClue::expected(const Dex& dex, const FullSet& guess) const {
    const auto worked = work(dex, guess);
    return worked ? worked->first.at(92) / worked->second : 0;
}

double DamageClue::chance(const Dex& dex, const FullSet& guess) const {
    const auto worked = work(dex, guess);
    if (!worked) return 1;
    const auto& [result, full] = *worked;
    int exact = 0;
    double near = 0;
    for (int roll = 85; roll <= 100; roll++) {
        const double damage = result.at(roll) / full;
        const double miss = std::max({0.0, least - damage, damage - most});
        exact += miss < 1e-6;
        near += std::exp(-miss / (kNearMiss * std::max(0.02, damage)));
    }
    return (exact + kNearShare * near) / 16 + kNeverZero;
}
