// Damage formula, following Showdown's order of operations and rounding.
#pragma once
#include "state.h"

struct DamageResult {
    int base = 0;          // damage before the random roll
    int stab = 4096;       // modifiers in 1/4096ths, as the game stores them
    double effectiveness = 1;
    bool burned = false;
    int finalMod = 4096;
    int protectMod = 4096; // below 4096 when hitting through Protect at reduced power
    int fixed = -1;        // Seismic Toss and similar: ignores everything above
    Type type = Type::Normal;
    Category category = Category::Physical;
    bool contact = false;

    // roll is 85..100
    int at(int roll) const;
};

struct HitContext {
    bool allOut = false;            // Fickle Beam at double power
    bool crit = false;
    int hit = 1;                 // which hit of a multi-hit move
    bool attackerMovesLast = false;
    bool fullHpAtStart = true;   // Multiscale only softens the first hit
    bool throughProtect = false; // Unseen Fist or Piercing Drill against Protect
};

Type resistBerryType(Item item);   // None when it is not such a berry
// Abilities after Neutralizing Gas.
Ability silencedAbilityOf(const State& s, int side);     // the slow way, when something may keep it from working
// The ability that works now. This is asked more often than anything else, so the usual case is answered right here.
inline Ability abilityOf(const State& s, int side) {
    const Side &me = s.sides[side], &foe = s.sides[1 - side];
    if (me.active < 0) return Ability::None;
    const Ability own = me.mon().ability;
    if (own != Ability::neutralizinggas && !me.has(Vol::GastroAcid) && (foe.active < 0 || foe.mon().ability != Ability::neutralizinggas)) return own;
    return silencedAbilityOf(s, side);
}
// The target's ability after Mold Breaker and similar.
Ability targetAbility(const State& s, int attacker, const MoveData& move);
Type moveType(const Dex& dex, const State& s, int attacker, const MoveData& move);
bool isGrounded(const State& s, int side);
int weightOf(const Mon& mon, Ability ability);   // hectograms
// Mold Breaker and its kind, or a move such as Sunsteel Strike; and the abilities that they switch off.
bool breaksAbilities(const State& s, int attacker, const MoveData& move);
bool breakable(Ability a);
bool cannotBeSuppressed(Ability a);   // not even Neutralizing Gas and Gastro Acid stop these
// Whether this side may eat a berry now: not while it faces Unnerve.
bool mayEat(const State& s, int side);
bool isMoveLocked(const State& s, int side);   // by a Choice item or Gorilla Tactics
// The types that count right now: Roost takes Flying away until the turn ends, and Terastallizing replaces them.
std::array<Type, 2> typesNow(const Mon& mon, const Side& side);
// Puts items to sleep that Magic Room or Klutz keeps from working, and wakes them up again.
void settleItems(State& s);
bool hasType(const Mon& mon, const Side& side, Type t);
Weather activeWeather(const State& s);
// The weather as this side's own moves see it: Mega Sol always attacks as if in sun.
Weather weatherForMoves(const State& s, int side);
int boostedStat(int value, int stage);
int effectiveSpeed(const State& s, int side);
bool makesContact(const State& s, int attacker, const MoveData& move);
bool canLoseItem(const Mon& mon);

DamageResult calcDamage(const Dex& dex, const State& s, int attacker, const MoveData& move, const HitContext& ctx = {});
