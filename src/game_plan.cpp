#include "game_plan.h"

#include <algorithm>
#include <cmath>
#include <utility>

// A move's usual damage per turn, as a share of the target's full HP. The roll is a little above
// average (92.5) to make up for critical hits. The numbers in this file were chosen because they
// predict the winners of practice battles best.
static float usualDamage(const Dex& dex, const State& s, int attacker, const MoveData& move) {
    if (move.selfdestruct || move.special == Special::finalgambit) return 0;   // no way to win a duel
    double damage = calcDamage(dex, s, attacker, move).at(96) * (move.accuracy ? move.accuracy / 100.0 : 1.0);
    if (move.maxHits > 1) damage *= (move.minHits + move.maxHits) / 2.0;
    // Moves that only work now and then.
    if (move.special == Special::fakeout || move.special == Special::firstimpression) damage *= 0.1;
    else if (move.special == Special::focuspunch || move.has(F_FUTURE)) damage *= 0.33;
    else if (move.has(F_CHARGE) || move.has(F_CANTUSETWICE) || move.selfVol == Vol::MustRecharge) damage *= 0.5;
    else if (move.special == Special::suckerpunch || move.special == Special::thunderclap) damage *= 0.75;
    return static_cast<float>(damage / s.sides[1 - attacker].mon().maxhp);
}

// Whether this move goes before the usual ones and can hit this target. Fake Out and First Impression
// only work on the first turn, so they don't finish duels.
static bool goesFirst(const State& s, int attacker, const MoveData& move) {
    const bool glide = move.special == Special::grassyglide && s.terrain == Terrain::Grassy && isGrounded(s, attacker);
    if (move.priority + glide <= 0 || move.special == Special::fakeout || move.special == Special::firstimpression) return false;
    if (s.terrain == Terrain::Psychic && isGrounded(s, 1 - attacker)) return false;
    const Ability target = targetAbility(s, attacker, move);
    return target != Ability::dazzling && target != Ability::queenlymajesty && target != Ability::armortail;
}

GamePlan::GamePlan(const Dex& dex, const State& start, bool priority, bool weakOnes, bool otherFields) : dex_(dex), styles_(dex, start), weather_(start.weather), terrain_(start.terrain), weakOnes_(weakOnes) {
    if (otherFields) {
        // What is there now can also end.
        std::vector<Weather> weathers{Weather::None};
        std::vector<Terrain> terrains{Terrain::None};
        const auto add = [](auto& list, auto x) { if (std::find(list.begin(), list.end(), x) == list.end()) list.push_back(x); };
        for (const Side& side : start.sides)
            for (const Mon& m : side.mons) {
                if (!m.alive()) continue;
                add(weathers, StyleFacts::weatherFrom(dex, m));
                add(terrains, StyleFacts::terrainFrom(dex, m));
            }
        State other = start;
        for (const Weather w : weathers) if (w != start.weather) { other.weather = w; others_.emplace_back(dex, other, priority, weakOnes, false); }
        other.weather = start.weather;
        for (const Terrain t : terrains) if (t != start.terrain) { other.terrain = t; others_.emplace_back(dex, other, priority, weakOnes, false); }
    }

    // The same Pokemon on an empty field, without boosts and status: look() adds those.
    State field;
    field.weather = start.weather;
    field.terrain = start.terrain;
    std::array<std::array<std::array<Mon, 2>, 6>, 2> forms;   // now, and after using the gimmick
    std::array<std::array<int, 6>, 2> formCount{};
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < 6; i++) {
            Mon m = start.sides[side].mons[i];
            if (m.species < 0 || !m.alive()) continue;
            Fighter& f = fighters_[side][i];
            f.species = m.species;
            f.terastallized = m.terastallized;
            f.status = m.status;
            f.item = m.item;
            f.burnHurts = m.ability != Ability::guts && m.ability != Ability::magicguard && m.ability != Ability::flareboost;
            f.poisonHurts = m.ability != Ability::poisonheal && m.ability != Ability::magicguard && m.ability != Ability::toxicboost;
            if (m.item == Item::leftovers || (m.item == Item::blacksludge && (m.types[0] == Type::Poison || m.types[1] == Type::Poison))) f.recovery += 1 / 16.0f;
            f.ignoresBoosts = m.ability == Ability::unaware;
            f.breaksAbilities = m.ability == Ability::moldbreaker || m.ability == Ability::teravolt || m.ability == Ability::turboblaze;
            m.status = Status::None;
            forms[side][i] = {m, m};
            formCount[side][i] = 1;
            if (!start.sides[side].gimmickUsed) {
                Mon& changed = forms[side][i][1];
                if (dex.rules().gimmick == rules::Gimmick::Terastallize) changed.terastallized = changed.teraType != Type::None;
                else if (canMegaEvolve(dex, changed)) { changeForme(dex, changed); f.startForm = 1; }
                if (changed.terastallized != m.terastallized || changed.species != m.species) formCount[side][i] = 2;
            }
            field.sides[side].active = static_cast<int8_t>(i);
            field.sides[side].mons[i] = m;
            for (int form = 0; form < 2; form++) {
                field.sides[side].mons[i] = forms[side][i][form];
                f.speed[form] = static_cast<float>(effectiveSpeed(field, side));
            }

            f.heals = m.ability == Ability::regenerator;
            f.ignoresHazards = m.item == Item::heavydutyboots || m.ability == Ability::magicguard;
            f.grounded = m.types[0] != Type::Flying && m.types[1] != Type::Flying && m.ability != Ability::levitate;
            for (const Type type : m.types) if (type != Type::None) f.rocks *= static_cast<float>(dex.effectiveness(Type::Rock, type));
            for (const MoveSlot& slot : m.moves) {
                if (slot.id < 0 || slot.pp <= 0) continue;
                const MoveData& move = dex.move(slot.id);
                f.holdsOut |= move.has(F_HEAL) && !move.damaging() && !move.healingWish;
                f.heals |= f.holdsOut;
                f.helps |= move.healingWish || move.pivot || move.sideCond != SideCond::None || move.special == Special::defog || move.special == Special::rapidspin ||
                           move.special == Special::mortalspin || move.special == Special::knockoff || (!move.damaging() && !move.targetsSelf && move.status != Status::None);
                if (move.damaging()) continue;
                // Swords Dance and similar. Belly Drum costs too much to count on.
                const Boosts& up = move.hasSelfBoosts ? move.selfBoosts : move.boosts;
                if (!(move.hasSelfBoosts || (move.hasBoosts && move.targetsSelf))) continue;
                if (up[ATK] <= 0 && up[SPA] <= 0 && up[SPE] <= 0) continue;
                auto factor = [](int stages) { return stages > 0 ? 1 + 0.5f * stages : 1.0f; };
                f.canSetUp = true;
                f.setupAttack = {std::max(f.setupAttack[0], factor(up[ATK])), std::max(f.setupAttack[1], factor(up[SPA]))};
                f.setupSpeed = std::max(f.setupSpeed, factor(up[SPE]));
            }
        }
    }
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 6; i++)
            for (int j = 0; j < 6; j++)
                for (int mine = 0; mine < formCount[side][i]; mine++)
                    for (int theirs = 0; theirs < formCount[1 - side][j]; theirs++) {
                        field.sides[side].active = static_cast<int8_t>(i);
                        field.sides[1 - side].active = static_cast<int8_t>(j);
                        field.sides[side].mons[i] = forms[side][i][mine];
                        field.sides[1 - side].mons[j] = forms[1 - side][j][theirs];
                        for (const MoveSlot& slot : forms[side][i][mine].moves) {
                            if (slot.id < 0 || slot.pp <= 0) continue;
                            const MoveData& move = dex.move(slot.id);
                            if (!move.damaging()) continue;
                            float& best = damage_[side][i][mine][theirs][move.category == Category::Physical ? kPhysical : kSpecial][j];
                            const float usual = usualDamage(dex, field, side, move);
                            best = std::max(best, usual);
                            if (!priority || usual <= 0 || !goesFirst(field, side, move)) continue;
                            float& quick = quick_[side][i][mine][theirs][move.category == Category::Physical ? kPhysical : kSpecial][j];
                            quick = std::max(quick, usual);
                            hasQuick_[side][i] = anyQuick_ = true;
                        }
                    }

    State calm = start;
    for (Side& side : calm.sides) side.boosts = {};
    const std::array<Shape, 2> shapes{shapeOf(calm, 0), shapeOf(calm, 1)};
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 6; i++) {
            prepared_[side][i] = damagePerTurn(side, i, shapes[side], shapes[1 - side], {1, 1});
            preparedSetup_[side][i] = damagePerTurn(side, i, shapes[side], shapes[1 - side], fighters_[side][i].setupAttack);
        }
}

static float boostFactor(int stage) { return stage >= 0 ? (2 + stage) / 2.0f : 2.0f / (2 - stage); }

// What the items that matter most in a duel do for their holder.
struct ItemHelp { float speed = 1, physical = 1, special = 1; bool heals = false; };
static ItemHelp helpOf(Item item) {
    switch (item) {
        case Item::choicescarf: return {1.5f, 1, 1, false};
        case Item::choiceband: return {1, 1.5f, 1, false};
        case Item::choicespecs: return {1, 1, 1.5f, false};
        case Item::lifeorb: return {1, 1.3f, 1.3f, false};
        case Item::leftovers: return {1, 1, 1, true};
        default: return {};
    }
}

GamePlan::Shape GamePlan::shapeOf(const State& s, int side) const {
    const Side& team = s.sides[side];
    Shape shape;
    for (int i = 0; i < 6; i++) {
        const Mon& m = team.mons[i];
        const Fighter& f = fighters_[side][i];
        if (!m.alive() || f.species < 0) continue;
        shape.count++;
        shape.alive[i] = 1;
        shape.hp[i] = static_cast<float>(m.hp) / m.maxhp;
        shape.wear[i] = -f.recovery;
        // startForm is 1 when it could Mega Evolve. It keeps that until its team uses Mega Evolution on another one.
        shape.form[i] = f.startForm ? !team.gimmickUsed || m.species != f.species : m.terastallized != f.terastallized;
        shape.speed[i] = f.speed[shape.form[i]];
        shape.changed[i] = shape.form[i] != f.startForm || m.status != f.status;
        float attack[2] = {1, 1};
        switch (m.status) {
            case Status::Burn: if (f.burnHurts) { attack[kPhysical] = 0.5f; shape.wear[i] += 1 / 16.0f; } break;
            case Status::Paralysis: shape.speed[i] *= 0.5f; attack[0] = attack[1] = 0.75f; break;
            case Status::Poison: if (f.poisonHurts) shape.wear[i] += 1 / 8.0f; break;
            case Status::Toxic: if (f.poisonHurts) shape.wear[i] += 3 / 16.0f; break;
            case Status::Sleep: case Status::Freeze: attack[0] = attack[1] = 0.6f; break;
            case Status::None: break;
        }
        if (m.item != f.item) {   // Trick or Knock Off: take away what the old item did and add what the new one does
            const ItemHelp before = helpOf(f.item), now = helpOf(m.item);
            shape.changed[i] = true;
            shape.speed[i] *= now.speed / before.speed;
            attack[kPhysical] *= now.physical / before.physical;
            attack[kSpecial] *= now.special / before.special;
            if (now.heals != before.heals) shape.wear[i] += before.heals ? 1 / 16.0f : -1 / 16.0f;
        }
        shape.attack[kPhysical][i] = attack[kPhysical];
        shape.attack[kSpecial][i] = attack[kSpecial];
        shape.defense[kPhysical][i] = shape.defense[kSpecial][i] = 1;
    }
    const auto& up = team.boosts;
    if (const int a = team.active; a >= 0 && shape.alive[a] > 0 && (up[ATK] | up[DEF] | up[SPA] | up[SPD] | up[SPE])) {
        shape.changed[a] = true;
        shape.active = a;
        shape.boost = {boostFactor(team.boosts[ATK]), boostFactor(team.boosts[SPA])};
        shape.defense[kPhysical][a] = 1 / boostFactor(team.boosts[DEF]);
        shape.defense[kSpecial][a] = 1 / boostFactor(team.boosts[SPD]);
        shape.speed[a] *= boostFactor(team.boosts[SPE]);
    }
    for (const bool changed : shape.changed) shape.anyChanged |= changed;
    return shape;
}

// std::max gives back a reference, which keeps the compiler from calculating with several at once.
static inline float larger(float a, float b) { return a > b ? a : b; }

std::array<GamePlan::Six, 2> GamePlan::attackOn(int side, int slot, const Shape& me, const Shape& them, const std::array<float, 2>& boost) const {
    const Fighter& attacker = fighters_[side][slot];
    std::array<Six, 2> out;
    for (int kind = 0; kind < 2; kind++) {
        const float usual = me.attack[kind][slot], boosted = usual * boost[kind] * (slot == me.active ? me.boost[kind] : 1.0f);
        for (int j = 0; j < 6; j++) {
            const bool stopped = fighters_[1 - side][j].ignoresBoosts && !attacker.breaksAbilities;
            out[kind][j] = (stopped ? usual : boosted) * (attacker.ignoresBoosts ? 1.0f : them.defense[kind][j]);
        }
    }
    return out;
}

GamePlan::Six GamePlan::damagePerTurn(int side, int slot, const Shape& me, const Shape& them, const std::array<float, 2>& boost) const {
    const auto& forms = damage_[side][slot][me.form[slot]];
    std::array<Six, 2> base = forms[0];
    for (int j = 0; j < 6; j++) if (them.form[j]) for (int kind = 0; kind < 2; kind++) base[kind][j] = forms[1][kind][j];
    const std::array<Six, 2> times = attackOn(side, slot, me, them, boost);
    Six out;
    for (int j = 0; j < 6; j++) {
        const float hit = larger(base[kPhysical][j] * times[kPhysical][j], base[kSpecial][j] * times[kSpecial][j]);
        out[j] = larger(hit + them.wear[j], 0.08f);   // nothing holds out forever
    }
    return out;
}

GamePlan::Six GamePlan::quickDamage(int side, int slot, const Shape& me, const Shape& them, const std::array<float, 2>& boost) const {
    Six out{};
    if (!hasQuick_[side][slot] || me.alive[slot] == 0) return out;
    const auto& forms = quick_[side][slot][me.form[slot]];
    const std::array<Six, 2> times = attackOn(side, slot, me, them, boost);
    for (int j = 0; j < 6; j++) {
        const std::array<Six, 2>& base = forms[them.form[j]];
        out[j] = larger(base[kPhysical][j] * times[kPhysical][j], base[kSpecial][j] * times[kSpecial][j]);
    }
    return out;
}

void GamePlan::damageTable(int side, const Shape& me, const Shape& them, std::array<Six, 6>& out) const {
    out = prepared_[side];
    if (!me.anyChanged && !them.anyChanged) return;
    for (int i = 0; i < 6; i++)
        if (me.alive[i] > 0 && (me.changed[i] || them.anyChanged)) out[i] = damagePerTurn(side, i, me, them, {1, 1});
}

GamePlan::Six GamePlan::afterSetup(int side, int slot, const Shape& me, const Shape& them) const {
    if (!me.changed[slot] && !them.anyChanged) return preparedSetup_[side][slot];
    return damagePerTurn(side, slot, me, them, fighters_[side][slot].setupAttack);
}

// Whole turns needed to take this much HP.
static inline float hitsFor(float hp, float perTurn) { return static_cast<float>(static_cast<int>(hp / perTurn + 0.99f)); }

// 1 for a lead, 0 when behind, and half of each for a tie.
static inline float oneIfAhead(float lead) { return (lead > 0 ? 0.5f : 0.0f) + (lead >= 0 ? 0.5f : 0.0f); }

// Who moves first in the turn that decides a duel. The faster one, unless the other can deal the last
// bit of damage with a priority move. When both can, speed decides again.
static inline float firstAtTheEnd(float faster, float weCan, float theyCan) { return larger(0, faster + weCan - theyCan > 1 ? 1 : faster + weCan - theyCan); }

// 1 when `quick` is enough for what is left of the HP after all hits but the last.
static inline float finishes(float quick, float hp, float hits, float perTurn) { return quick > 0 && quick >= hp - (hits - 1) * perTurn ? 1.0f : 0.0f; }

// This runs for every position the search judges. The loops over j go over all six foes, dead
// ones too, and calculate with 0 and 1 instead of branching. That suits the processor best.
const GamePlan& GamePlan::fieldOf(const State& s) const {
    if (s.weather == weather_ && s.terrain == terrain_) return *this;
    // When both changed, the weather decides. That is rare.
    for (const GamePlan& p : others_) if (p.weather_ == s.weather && (p.terrain_ == s.terrain || s.weather != weather_)) return p;
    return *this;
}

std::array<GamePlan::Facts, 2> GamePlan::lookHere(const State& s) const {
    const std::array<Shape, 2> shapes{shapeOf(s, 0), shapeOf(s, 1)};
    std::array<Facts, 2> facts;
    if (!shapes[0].count || !shapes[1].count) return facts;
    std::array<std::array<Six, 6>, 2> damage;   // [side][ours][theirs]: dealt per turn
    std::array<std::array<Six, 6>, 2> taken;    // the same numbers, but [side][ours][theirs]: received
    for (int side = 0; side < 2; side++)
        damageTable(side, shapes[side], shapes[1 - side], damage[side]);
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++) taken[1 - side][j][i] = damage[side][i][j];

    std::array<std::array<Six, 6>, 2> quick{}, quickTaken{};   // the same two tables for moves with priority
    if (anyQuick_)
        for (int side = 0; side < 2; side++)
            for (int i = 0; i < 6; i++) {
                quick[side][i] = quickDamage(side, i, shapes[side], shapes[1 - side], {1, 1});
                for (int j = 0; j < 6; j++) quickTaken[1 - side][j][i] = quick[side][i][j];
            }

    const float direction = s.trickRoom ? -1.0f : 1.0f;
    const Shape &a = shapes[0], &b = shapes[1];
    Six ourBest{}, duels[2]{};                  // ourBest: the most HP one of ours keeps after beating each foe
    float theirAnswers = 0;
    const int inBattle[2] = {s.sides[0].active, s.sides[1].active};
    const bool up[2] = {inBattle[0] >= 0 && a.alive[inBattle[0]] > 0, inBattle[1] >= 0 && b.alive[inBattle[1]] > 0};
    for (int i = 0; i < 6; i++) {
        if (a.alive[i] == 0) continue;
        Six ourLeft, theirLeft;
        for (int j = 0; j < 6; j++) {
            const float ours = damage[0][i][j], theirs = taken[0][i][j];
            const float weNeed = hitsFor(b.hp[j], ours), theyNeed = hitsFor(a.hp[i], theirs);
            const float weCan = finishes(quick[0][i][j], b.hp[j], weNeed, ours), theyCan = finishes(quickTaken[0][i][j], a.hp[i], theyNeed, theirs);
            const float first = firstAtTheEnd(oneIfAhead((a.speed[i] - b.speed[j]) * direction), weCan, theyCan);
            // Moving first decides a race of equal length.
            const float win = oneIfAhead(theyNeed - weNeed + first - 0.5f);
            // Whoever is about to fall still gets a hit in with a priority move.
            const float lastHit = first * (1 - weCan) * quickTaken[0][i][j], ourLastHit = (1 - first) * (1 - theyCan) * quick[0][i][j];
            ourLeft[j] = b.alive[j] * win * larger(0.05f, a.hp[i] - theirs * (weNeed - first) - lastHit);
            theirLeft[j] = b.alive[j] * (1 - win) * larger(0.05f, b.hp[j] - ours * (theyNeed - (1 - first)) - ourLastHit);
        }
        if (!up[0] && up[1]) facts[0].freeEntry = std::max<double>(facts[0].freeEntry, ourLeft[inBattle[1]]);
        if (up[0] && !up[1] && i == inBattle[0]) for (int j = 0; j < 6; j++) facts[1].freeEntry = std::max<double>(facts[1].freeEntry, theirLeft[j]);
        float theirBest = 0;
        for (int j = 0; j < 6; j++) {
            duels[0][j] += ourLeft[j];
            duels[1][j] += theirLeft[j];
            ourBest[j] = larger(ourBest[j], ourLeft[j]);
        }
        for (int j = 0; j < 6; j++) theirBest = larger(theirBest, theirLeft[j]);
        theirAnswers += theirBest;
        if (i == s.sides[0].active && s.sides[1].active >= 0) {
            facts[0].activeDuel = ourLeft[static_cast<size_t>(s.sides[1].active)];
            facts[1].activeDuel = theirLeft[static_cast<size_t>(s.sides[1].active)];
        }
    }
    auto sum = [](const Six& x) { return x[0] + x[1] + x[2] + x[3] + x[4] + x[5]; };
    const float pairs = static_cast<float>(a.count * b.count);
    facts[0].duels = sum(duels[0]) / pairs;
    facts[1].duels = sum(duels[1]) / pairs;
    facts[0].answers = sum(ourBest) / b.count;
    facts[1].answers = theirAnswers / a.count;

    for (int side = 0; side < 2; side++) {
        const Shape &mine = shapes[side], &theirs = shapes[1 - side];
        Facts& f = facts[side];
        // A healing move gives back half of the HP, so whoever takes less than that per turn can stay.
        Six holds{}, easily{};
        for (int i = 0; i < 6; i++) {
            if (mine.alive[i] == 0 || !fighters_[side][i].holdsOut) continue;
            for (int j = 0; j < 6; j++) {
                const float hit = taken[side][i][j];
                holds[j] = larger(holds[j], (0.55f - hit) / 0.3f);
                easily[j] = larger(easily[j], (0.3f - hit) / 0.2f);
            }
        }
        for (int j = 0; j < 6; j++) {
            f.holds += theirs.alive[j] * std::min(1.0f, holds[j]) / static_cast<float>(theirs.count);
            f.holdsEasily += theirs.alive[j] * std::min(1.0f, easily[j]) / static_cast<float>(theirs.count);
        }
        for (int i = 0; i < 6; i++) {
            if (mine.alive[i] == 0) continue;
            const Fighter& fighter = fighters_[side][i];
            const bool fighting = i == inBattle[side];
            const int foe = up[1 - side] ? inBattle[1 - side] : -1;
            for (int setup = 0; setup <= fighter.canSetUp; setup++) {
                // The HP it costs to beat them all in a row. A boost costs one turn first; take their
                // average hit for it.
                const Six dealt = setup ? afterSetup(side, i, mine, theirs) : damage[side][i];
                const Six quickDealt = setup && anyQuick_ ? quickDamage(side, i, mine, theirs, fighter.setupAttack) : quick[side][i];
                const float speed = mine.speed[i] * (setup ? fighter.setupSpeed : 1), extra = setup ? 1.0f / theirs.count : 0;
                Six costs;
                for (int j = 0; j < 6; j++) {
                    const float hits = hitsFor(theirs.hp[j], dealt[j]), weCan = finishes(quickDealt[j], theirs.hp[j], hits, dealt[j]);
                    const float first = firstAtTheEnd(oneIfAhead((speed - theirs.speed[j]) * direction), weCan, 0);
                    costs[j] = theirs.alive[j] * ((hits - first + extra) * taken[side][i][j] + first * (1 - weCan) * quickTaken[side][i][j]);
                }
                const float cost = sum(costs);
                const double sweep = cost < mine.hp[i] ? 1 : mine.hp[i] / cost;
                if (f.sweeper < 0 || sweep > f.sweep) {
                    f.sweep = sweep;
                    f.sweeper = i;
                    f.readySweep = fighting || foe < 0 ? sweep : sweep * larger(0, 1 - taken[side][i][foe] / larger(0.01f, mine.hp[i]));
                }
                if (fighting) f.activeSweep = std::max(f.activeSweep, sweep);
                if (fighting && setup && foe >= 0) {
                    float average = 0;
                    for (int j = 0; j < 6; j++) average += theirs.alive[j] * taken[side][i][j] * extra;
                    const float now = cost - average + taken[side][i][foe];
                    f.setup = now < mine.hp[i] ? 1 : mine.hp[i] / now;
                }
            }
        }
        if (weakOnes_) lookAtWeak(s, side, shapes, damage[side], quick[side], f);
    }
    return facts;
}

void GamePlan::lookAtWeak(const State& s, int side, const std::array<Shape, 2>& shapes, const std::array<Six, 6>& damage, const std::array<Six, 6>& quick, Facts& f) const {
    static constexpr float kWeak = 0.35f;
    static constexpr float kSpikes[4] = {0, 1 / 8.0f, 1 / 6.0f, 1 / 4.0f};
    const Shape &mine = shapes[side], &theirs = shapes[1 - side];
    const Side& team = s.sides[side];
    for (int i = 0; i < 6; i++) {
        if (mine.alive[i] == 0 || mine.hp[i] > kWeak) continue;
        const Fighter& fighter = fighters_[side][i];
        f.weak++;
        const float entry = i == team.active || fighter.ignoresHazards ? 0 : (team.stealthRock ? fighter.rocks : 0) + (fighter.grounded ? kSpikes[team.spikes] : 0);
        if (entry >= mine.hp[i]) { f.weakStuck++; continue; }
        float strike = 0;
        for (int j = 0; j < 6; j++) {
            const float first = oneIfAhead((mine.speed[i] - theirs.speed[j]) * (s.trickRoom ? -1.0f : 1.0f));
            strike += theirs.alive[j] * std::min(theirs.hp[j], larger(first * damage[i][j], quick[i][j]));
        }
        f.weakStrike += strike / theirs.count;
        f.weakHeals += fighter.heals;
        f.weakHelps += fighter.helps;
    }
}

std::string GamePlan::describe(const State& s, int side) const {
    const Facts facts = look(s)[side];
    if (facts.sweeper < 0) return "";
    auto name = [&](int team, int slot) { return dex_.species(s.sides[team].mons[slot].species).name; };
    std::string text = name(side, facts.sweeper) + " could win this late";
    // Take each foe away in turn: the one whose absence helps most is in the way.
    if (facts.sweep >= 1) return text;
    int blocker = -1;
    double most = facts.sweep;
    for (int j = 0; j < 6; j++) {
        State without = s;
        if (!without.sides[1 - side].mons[j].alive()) continue;
        without.sides[1 - side].mons[j].hp = 0;
        const Facts then = look(without)[side];
        if (then.sweeper == facts.sweeper && then.sweep > most) { most = then.sweep; blocker = j; }
    }
    if (blocker >= 0) text += ", " + name(1 - side, blocker) + " is most in the way";
    return text;
}
