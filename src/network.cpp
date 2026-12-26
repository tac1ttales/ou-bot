#include "network.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "damage.h"

// Newer processors can do 8 multiplications at once. Eight is a group of 8 numbers for that, and
// OUBOT_FAST compiles a function twice and picks the version that fits when the program starts.
#if defined(__GNUC__) && !defined(__clang__) && defined(__x86_64__) && defined(__linux__)
#define OUBOT_FAST __attribute__((target_clones("default", "arch=x86-64-v3")))
#define OUBOT_INLINE inline __attribute__((always_inline))
#else
#define OUBOT_FAST
#define OUBOT_INLINE inline
#endif
#if defined(__GNUC__)
typedef float Eight __attribute__((vector_size(32)));
#else
struct Eight {
    float x[8];
    float& operator[](int i) { return x[i]; }
};
#endif

// ---------------------------------------------------------------- once per search

// The facts about a Pokemon, in order. The first ones change during a battle.
enum Fact {
    FHp, FHpSquared, FBurned, FParalyzed, FPoisoned, FToxic, FAsleep, FFrozen, FItem, FRocks, FSpikes, FToxicSpikes, FWeb, FActive, FTera,
    FHealingLeft, FAttacksLeft, FUnseen, FStatusTurns, FJustCameIn,
    // the rest is worked out once
    FHeals, FPivot, FSetsHazards, FClearsHazards, FSpreadsStatus, FBoosts, FStopsBoosts, FRegenerator, FChoice, FLeftovers, FFast,
    FCount
};
static_assert(FCount == kMonFacts);

Matchups::Matchups(const Dex& dex, const State& root) : plan_(dex, root), hits_{}, singles_{}, facts_{}, heals_{} {
    for (int side = 0; side < 2; side++) {
        const Side& me = root.sides[side];
        for (int i = 0; i < 6; i++) {
            const Mon& m = me.mons[i];
            if (!m.alive()) continue;
            auto& f = facts_[side][i];
            for (const MoveSlot& slot : m.moves) {
                if (slot.id < 0) continue;
                const MoveData& move = dex.move(slot.id);
                if (!move.damaging() && (move.heal > 0 || move.has(F_HEAL)) && move.special != Special::healbell) f[FHeals] = 1;
                if (move.pivot) f[FPivot] = 1;
                if (move.sideCond == SideCond::StealthRock || move.sideCond == SideCond::Spikes || move.sideCond == SideCond::ToxicSpikes || move.sideCond == SideCond::StickyWeb ||
                    move.special == Special::stoneaxe || move.special == Special::ceaselessedge) f[FSetsHazards] = 1;
                if (move.special == Special::rapidspin || move.special == Special::defog || move.special == Special::mortalspin || move.special == Special::tidyup || move.special == Special::courtchange) f[FClearsHazards] = 1;
                if (!move.damaging() && move.status != Status::None) f[FSpreadsStatus] = 1;
                if (!move.damaging() && move.hasBoosts && move.targetsSelf && (move.boosts[ATK] > 0 || move.boosts[SPA] > 0 || move.boosts[SPE] > 0)) f[FBoosts] = 1;
                if (move.forceSwitch || move.special == Special::haze || move.special == Special::clearsmog) f[FStopsBoosts] = 1;
            }
            if (m.ability == Ability::unaware) f[FStopsBoosts] = 1;
            f[FRegenerator] = m.ability == Ability::regenerator;
            f[FChoice] = m.item == Item::choiceband || m.item == Item::choicescarf || m.item == Item::choicespecs;
            f[FLeftovers] = m.item == Item::leftovers || m.item == Item::blacksludge;
            f[FFast] = static_cast<float>(m.stats[SPE]) / 400;
            heals_[side][i] = f[FHeals] > 0;
        }
    }

    // Send every pair into an empty arena and look at each move.
    State arena;
    arena.weather = root.weather;
    arena.weatherTurns = root.weatherTurns;
    arena.terrain = root.terrain;
    arena.terrainTurns = root.terrainTurns;
    for (int side = 0; side < 2; side++) {
        const Side &me = root.sides[side], &foe = root.sides[1 - side];
        arena.sides[side] = Side{};
        arena.sides[1 - side] = Side{};
        arena.sides[side].mons = me.mons;           // the others matter too, for Last Respects
        arena.sides[1 - side].mons = foe.mons;
        auto possible = [](const Side& s, const Mon& m, bool tera) { return tera ? m.terastallized || (!s.gimmickUsed && m.teraType != Type::None) : !m.terastallized; };
        auto enter = [&](int which, int slot, bool tera) {
            Side& there = arena.sides[which];
            there.mons[slot] = root.sides[which].mons[slot];
            there.active = static_cast<int8_t>(slot);
            Mon& m = there.mons[slot];
            m.status = Status::None;                // a burn is counted in look()
            if (tera && !m.terastallized) {
                m.terastallized = true;
                if (m.teraType != Type::Stellar) m.types[0] = m.teraType, m.types[1] = Type::None;
            }
        };
        for (int i = 0; i < 6; i++) for (int t = 0; t < 2; t++) {
            if (!me.mons[i].alive() || !possible(me, me.mons[i], t)) continue;
            enter(side, i, t);
            for (int j = 0; j < 6; j++) for (int u = 0; u < 2; u++) {
                if (!foe.mons[j].alive() || !possible(foe, foe.mons[j], u)) continue;
                if (t && u && !me.mons[i].terastallized && !foe.mons[j].terastallized) continue;   // look() never asks for it
                enter(1 - side, j, u);
                Hit& hit = hits_[side][i][t][j][u];
                for (size_t k = 0; k < 4; k++) {
                    const MoveSlot& slot = me.mons[i].moves[k];
                    if (slot.id < 0) continue;
                    const MoveData& move = dex.move(slot.id);
                    if (!move.damaging() || move.selfdestruct || move.special == Special::fakeout || move.special == Special::firstimpression) continue;
                    const DamageResult r = calcDamage(dex, arena, side, move);
                    double damage = r.at(92) * (move.accuracy ? move.accuracy / 100.0 : 1.0);
                    if (move.maxHits > 1) damage *= me.mons[i].ability == Ability::skilllink ? move.maxHits : (move.minHits + move.maxHits) / 2.0;
                    if (move.has(F_CHARGE) || move.selfVol == Vol::MustRecharge) damage /= 2;
                    const float share = static_cast<float>(std::min(2.0, damage / foe.mons[j].maxhp));
                    const bool physical = r.category == Category::Physical;
                    float& best = physical ? hit.physical : hit.special;
                    best = std::max(best, share);
                    const bool now = t == me.mons[i].terastallized;
                    Hit& single = singles_[side][i][j][u][k];
                    if (now) (physical ? single.physical : single.special) = share;
                    if (move.priority > 0) {
                        float& quick = physical ? hit.quickPhysical : hit.quickSpecial;
                        quick = std::max(quick, share);
                        if (now) (physical ? single.quickPhysical : single.quickSpecial) = share;
                    }
                }
            }
            arena.sides[side].mons[i] = me.mons[i];
        }
    }
}

// ---------------------------------------------------------------- once per position

static float boostFactor(int stage) { return stage >= 0 ? (2 + stage) / 2.0f : 2.0f / (2 - stage); }

struct NetworkMemory {
    NetworkInputs in{};
    float pairs[2][6][6][kPairOutputs] = {};
    float mons[2][6][kMonOutputs] = {};        // the part of each sum that comes from the facts
    // Nothing about this Pokemon's attacks, defences and speed has changed.
    bool sameForm(const NetworkInputs& now, int side, int i) const { return now.alive[side][i] == in.alive[side][i] && now.forms[side][i] == in.forms[side][i] && now.trickRoom == in.trickRoom; }
    bool sameFacts(const NetworkInputs& now, int side, int i) const { return in.alive[side][i] && std::memcmp(now.mons[side][i], in.mons[side][i], sizeof in.mons[side][i]) == 0; }
};

void Network::look(const Dex& dex, const State& s, const Matchups& matchups, NetworkInputs& in, const NetworkMemory* memory, const TeamJudge* team) const {
    in.trickRoom = s.trickRoom;
    Form (&now)[2][6] = in.forms;
    for (int side = 0; side < 2; side++) {
        const Side& me = s.sides[side];
        in.active[side] = me.active >= 0 && me.mon().alive() ? me.active : -1;
        for (int i = 0; i < 6; i++) {
            const Mon& m = me.mons[i];
            in.alive[side][i] = m.alive();
            if (!m.alive()) continue;
            Form& n = now[side][i];
            n = Form{};
            const bool active = i == me.active;
            n.hp = static_cast<float>(m.hp) / m.maxhp;
            n.tera = m.terastallized;
            n.mayTera = !me.gimmickUsed && m.teraType != Type::None;
            n.speed = m.stats[SPE];
            if (active) {
                n.speed = effectiveSpeed(s, side);
                if (knowsLocks) n.lock = me.choiceLock;
                n.physical = boostFactor(me.boosts[ATK]);
                n.special = boostFactor(me.boosts[SPA]);
                n.takesPhysical = 1 / boostFactor(me.boosts[DEF]);
                n.takesSpecial = 1 / boostFactor(me.boosts[SPD]);
                if (me.has(Vol::Paradox)) {
                    if (me.paradoxStat == ATK) n.physical *= 1.3f;
                    if (me.paradoxStat == SPA) n.special *= 1.3f;
                    if (me.paradoxStat == DEF) n.takesPhysical /= 1.3f;
                    if (me.paradoxStat == SPD) n.takesSpecial /= 1.3f;
                }
            } else {
                if (m.item == Item::choicescarf) n.speed = n.speed * 3 / 2;
                if (m.status == Status::Paralysis) n.speed /= 2;
                if (me.tailwind) n.speed *= 2;
            }
            if (m.status == Status::Burn && m.ability != Ability::guts) n.physical *= 0.5f;
            if (me.reflect || me.auroraVeil) n.takesPhysical *= 0.5f;
            if (me.lightScreen || me.auroraVeil) n.takesSpecial *= 0.5f;

            float* f = in.mons[side][i];
            std::copy(matchups.facts(side, i).begin(), matchups.facts(side, i).end(), f);
            f[FHp] = n.hp;
            f[FHpSquared] = n.hp * n.hp;
            f[FBurned] = m.status == Status::Burn;
            f[FParalyzed] = m.status == Status::Paralysis;
            f[FPoisoned] = m.status == Status::Poison;
            f[FToxic] = m.status == Status::Toxic;
            f[FAsleep] = m.status == Status::Sleep;
            f[FFrozen] = m.status == Status::Freeze;
            f[FItem] = m.item != Item::None;
            f[FActive] = active;
            f[FTera] = m.terastallized;
            // Moves that were never used are still a secret to the other player.
            int healing = 0, attacks = 0, unseen = 0;
            for (const MoveSlot& slot : m.moves) {
                if (slot.id < 0) continue;
                const MoveData& move = dex.move(slot.id);
                if (move.damaging()) attacks += slot.pp;
                else if (move.has(F_HEAL)) healing = std::max<int>(healing, slot.pp);
                unseen += slot.pp >= move.pp;
            }
            f[FHealingLeft] = static_cast<float>(std::min(healing, 8)) / 8;
            f[FAttacksLeft] = static_cast<float>(std::min(attacks, 24)) / 24;
            f[FUnseen] = static_cast<float>(unseen) / 4;
            f[FStatusTurns] = static_cast<float>(std::min<int>(m.statusTurns, 6)) / 6;
            f[FJustCameIn] = active && me.turnsActive == 0;
            const bool careless = m.item != Item::heavydutyboots && m.ability != Ability::magicguard && !active;
            const bool grounded = careless && m.types[0] != Type::Flying && m.types[1] != Type::Flying && m.ability != Ability::levitate;
            float rocks = 0;
            if (careless && me.stealthRock) {
                rocks = 0.5f;                  // 1 = a quarter of its HP
                for (const Type t : m.types) if (t != Type::None) rocks *= static_cast<float>(dex.effectiveness(Type::Rock, t));
            }
            f[FRocks] = rocks;
            f[FSpikes] = grounded ? me.spikes / 3.0f : 0;
            f[FToxicSpikes] = grounded ? me.toxicSpikes / 2.0f : 0;
            f[FWeb] = grounded && me.stickyWeb;
        }
    }

    // The five numbers about one attacker and one target.
    auto attack = [&](int side, int i, int j, float* out) {
        const Form &a = now[side][i], &d = now[1 - side][j];
        const float physical = a.physical * d.takesPhysical, special = a.special * d.takesSpecial, left = 1 / d.hp;
        // Terastallizing during the search changes a locked move's damage a little. That is left out.
        const Matchups::Hit& hit = a.lock >= 0 ? matchups.single(side, i, j, d.tera, a.lock) : matchups.hit(side, i, a.tera, j, d.tera);
        const float best = std::max(hit.physical * physical, hit.special * special) * left;
        const float quick = std::max(hit.quickPhysical * physical, hit.quickSpecial * special) * left;
        out[0] = std::min(best, 1.0f);
        out[1] = best >= 1;
        out[2] = best >= 0.5f;
        out[3] = std::min(quick, 1.0f);
        out[4] = out[0];                      // the same if the attacker Terastallizes
        if (a.mayTera && !a.tera && a.lock < 0) {
            const Matchups::Hit& after = matchups.hit(side, i, true, j, d.tera);
            out[4] = std::min(1.0f, std::max(after.physical * physical, after.special * special) * left);
        }
    };
    bool same[2][6] = {};
    if (memory) for (int side = 0; side < 2; side++) for (int i = 0; i < 6; i++) same[side][i] = memory->sameForm(in, side, i);
    for (int i = 0; i < 6; i++) {
        if (!in.alive[0][i]) continue;
        for (int j = 0; j < 6; j++) {
            if (!in.alive[1][j] || (same[0][i] && same[1][j])) continue;
            float *ours = in.pairs[0][i][j], *theirs = in.pairs[1][j][i];
            attack(0, i, j, ours);
            attack(1, j, i, theirs);
            for (int k = 0; k < 5; k++) { ours[5 + k] = theirs[k]; theirs[5 + k] = ours[k]; }
            int faster = (now[0][i].speed > now[1][j].speed) - (now[0][i].speed < now[1][j].speed);
            if (s.trickRoom) faster = -faster;
            ours[10] = static_cast<float>(faster);
            theirs[10] = static_cast<float>(-faster);
            ours[11] = theirs[12] = matchups.heals(0, i);
            ours[12] = theirs[11] = matchups.heals(1, j);
        }
    }

    const Weights& weights = formula(s.sides[0].aliveCount() + s.sides[1].aliveCount());
    const std::array<SideSummary, 2> summaries = team ? summarize(dex, s, *team, &matchups.plan()) : summarize(dex, s, weights, weights.usesPlan() ? &matchups.plan() : nullptr);
    double lead = 0;
    for (int side = 0; side < 2; side++) {
        const SideSummary& summary = summaries[static_cast<size_t>(side)];
        std::copy_n(summary.facts.begin() + kFirstFact, kFormulaFacts, in.sides[side]);
        lead += side ? -summary.points : summary.points;
    }
    in.lead = static_cast<float>(lead / scale);
}

// A row of M numbers, held as groups of eight. The loops have a fixed length, so the compiler
// can keep everything in the processor's registers.
template <int M>
struct Row {
    static_assert(M % 8 == 0);
    Eight group[M / 8];
    OUBOT_INLINE void set(const float* from) { std::memcpy(group, from, sizeof group); }
    OUBOT_INLINE void write(float* to) const { std::memcpy(to, group, sizeof group); }
    OUBOT_INLINE void plus(const Row& other) {
        for (int g = 0; g < M / 8; g++) {
#if defined(__GNUC__)
            group[g] += other.group[g];
#else
            for (int k = 0; k < 8; k++) group[g][k] += other.group[g][k];
#endif
        }
    }
    // += x * row
    OUBOT_INLINE void add(float x, const float* row) {
        for (int g = 0; g < M / 8; g++) {
            Eight r;
            std::memcpy(&r, row + 8 * g, sizeof r);
#if defined(__GNUC__)
            group[g] += x * r;
#else
            for (int k = 0; k < 8; k++) group[g][k] += x * r[k];
#endif
        }
    }
    template <int N>
    OUBOT_INLINE void addAll(const float* inputs, const float (*table)[M]) {
        // Four sums at once: an addition takes a few ticks to finish, and the next one to the
        // same sum has to wait for it.
        Row a{}, b{}, c{};
        int i = 0;
        for (; i + 4 <= N; i += 4) {
            add(inputs[i], table[i]);
            a.add(inputs[i + 1], table[i + 1]);
            b.add(inputs[i + 2], table[i + 2]);
            c.add(inputs[i + 3], table[i + 3]);
        }
        for (; i < N; i++) add(inputs[i], table[i]);
        for (const Row* sum : {&a, &b, &c}) plus(*sum);
    }
    // Below 0 counts as 0. Without this step the network could only add things up, like the formula.
    OUBOT_INLINE void rectify() {
        for (int g = 0; g < M / 8; g++) {
#if defined(__GNUC__)
            group[g] = group[g] > 0 ? group[g] : Eight{};
#else
            for (int k = 0; k < 8; k++) group[g][k] = group[g][k] > 0 ? group[g][k] : 0;
#endif
        }
    }
};

OUBOT_FAST static float correction(const Network::Table& t, const NetworkInputs& in, const NetworkMemory* memory, NetworkMemory* note) {
    bool same[2][6] = {};
    if (memory) for (int side = 0; side < 2; side++) for (int i = 0; i < 6; i++) same[side][i] = memory->sameForm(in, side, i);
    float sides[2][kSideInputs];
    for (int side = 0; side < 2; side++) {
        Row<kMonOutputs> total{}, active{};
        for (int i = 0; i < 6; i++) {
            if (!in.alive[side][i]) continue;
            Row<kPairOutputs> all{}, versusActive{};
            for (int j = 0; j < 6; j++) {
                if (!in.alive[1 - side][j]) continue;
                Row<kPairOutputs> pair;
                if (same[side][i] && same[1 - side][j]) {
                    pair.set(memory->pairs[side][i][j]);
                } else {
                    pair.set(t.pair[kPairInputs]);
                    pair.addAll<kPairInputs>(in.pairs[side][i][j], t.pair);
                    pair.rectify();
                }
                if (note) pair.write(note->pairs[side][i][j]);
                all.plus(pair);
                if (j == in.active[1 - side]) versusActive = pair;
            }
            float inputs[2 * kPairOutputs];
            all.write(inputs);
            versusActive.write(inputs + kPairOutputs);
            Row<kMonOutputs> mon;
            if (memory && memory->sameFacts(in, side, i)) {
                mon.set(memory->mons[side][i]);
            } else {
                mon.set(t.mon[kMonInputs]);
                mon.addAll<kMonFacts>(in.mons[side][i], t.mon + 2 * kPairOutputs);
            }
            if (note) mon.write(note->mons[side][i]);
            mon.addAll<2 * kPairOutputs>(inputs, t.mon);
            mon.rectify();
            total.plus(mon);
            if (i == in.active[side]) active = mon;
        }
        total.write(sides[side]);
        active.write(sides[side] + kMonOutputs);
        std::copy(in.sides[side], in.sides[side] + kFormulaFacts, sides[side] + 2 * kMonOutputs);
    }
    // Asked once from each chair. The difference is what counts, so swapping sides turns it around exactly.
    float result = 0;
    for (int chair = 0; chair < 2; chair++) {
        Row<kHidden> row;
        row.set(t.hidden[2 * kSideInputs]);
        row.addAll<kSideInputs>(sides[chair], t.hidden);
        row.addAll<kSideInputs>(sides[1 - chair], t.hidden + kSideInputs);
        row.rectify();
        float hidden[kHidden];
        row.write(hidden);
        float sum = 0;
        for (int o = 0; o < kHidden; o++) sum += hidden[o] * t.out[o];
        result += chair ? -sum : sum;
    }
    return result;
}

void Network::setFormula(const Weights& weights, const Weights* late) {
    weights_ = weights;
    late_ = late ? *late : weights;
    for (size_t alive = 0; alive < mixed_.size(); alive++) {
        mixed_[alive] = weights_;
        for (size_t i = 0; i < kWeights; i++) mixed_[alive].points[i] += lateShare(static_cast<int>(alive)) * (late_.points[i] - weights_.points[i]);
    }
}

float Network::lead(const NetworkInputs& in, const NetworkMemory* memory) const { return in.lead + correction(table, in, memory, nullptr); }

double Network::evaluate(const Dex& dex, const State& s, const Matchups& matchups, const NetworkMemory* memory, const TeamJudge* team) const {
    if (s.over()) return s.result();
    NetworkInputs in;       // only the parts that count are filled in
    look(dex, s, matchups, in, memory, team);
    return 1.0 / (1.0 + std::exp(-static_cast<double>(lead(in, memory))));
}

std::shared_ptr<const NetworkMemory> Network::remember(const Dex& dex, const State& s, const Matchups& matchups) const {
    auto memory = std::make_shared<NetworkMemory>();
    look(dex, s, matchups, memory->in);
    correction(table, memory->in, nullptr, memory.get());
    return memory;
}

// ---------------------------------------------------------------- files

// A text file: the formula's weights and those for endgames, then "table" and all numbers in order.
void Network::save(const std::string& path, const std::string& comment) const {
    std::ofstream out(path);
    out << "# " << comment << "\nsize " << kNumbers << "\nscale " << scale << "\nlocks " << knowsLocks << "\n";
    char text[80];
    for (size_t i = 0; i < kWeights; i++) {
        std::snprintf(text, sizeof text, "%-20s %.4f %.4f\n", weightName(i), weights_.points[i], late_.points[i]);
        out << text;
    }
    out << "table\n";
    const float* numbers = reinterpret_cast<const float*>(&table);
    for (size_t i = 0; i < kNumbers; i++) {
        std::snprintf(text, sizeof text, "%.6g%c", static_cast<double>(numbers[i]), i % 16 == 15 ? '\n' : ' ');
        out << text;
    }
    out << "\n";
    if (!out.flush()) throw std::runtime_error("cannot save the network in " + path);
}

Network Network::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open network " + path);
    Network net;
    Weights early, late;
    early.points.fill(0);
    late.points.fill(0);
    size_t size = 0;
    std::vector<size_t> known;                 // the formula's facts about a side that this network learned with, in its order
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string name;
        double value;
        if (!(words >> name) || name[0] == '#') continue;
        if (name == "table") break;
        if (!(words >> value)) throw std::runtime_error("network line not understood: " + line);
        if (name == "size") size = static_cast<size_t>(value);
        else if (name == "scale") net.scale = value;
        else if (name == "locks") net.knowsLocks = value != 0;
        else for (size_t i = 0; i < kWeights; i++) {
            if (name != weightName(i)) continue;
            early.points[i] = value;
            if (!(words >> late.points[i])) late.points[i] = value;
            if (i >= kFirstFact) known.push_back(i - kFirstFact);
        }
    }
    // Weights that were added to the formula after the training count 0: the network doesn't know them.
    const size_t missing = kFormulaFacts - known.size();
    if (size + 2 * missing * kHidden != kNumbers) throw std::runtime_error(path + " was made for a network of another shape; train it again");
    net.setFormula(early, &late);
    auto read = [&](float* to, size_t count) {
        for (size_t i = 0; i < count; i++) if (!(in >> to[i])) throw std::runtime_error("network file ends too early: " + path);
    };
    Table& t = net.table;
    read(&t.pair[0][0], sizeof t.pair / sizeof(float));
    read(&t.mon[0][0], sizeof t.mon / sizeof(float));
    for (size_t chair = 0; chair < 2; chair++) {
        float (*rows)[kHidden] = t.hidden + chair * kSideInputs;
        read(rows[0], 2 * kMonOutputs * kHidden);
        for (const size_t fact : known) read(rows[2 * kMonOutputs + fact], kHidden);
    }
    read(t.hidden[2 * kSideInputs], kHidden);
    read(t.out, kHidden);
    return net;
}

JudgeMaker judgeWith(const Dex& dex, std::shared_ptr<const Network> network) {
    if (!network) return nullptr;
    return [&dex, network](const State& world, std::shared_ptr<const TeamJudge> team) {
        auto matchups = std::make_shared<const Matchups>(dex, world);
        return [&dex, network, matchups, team, memory = network->remember(dex, world, *matchups)](const State& s) { return network->evaluate(dex, s, *matchups, memory.get(), team.get()); };
    };
}

std::shared_ptr<const Network> chooseNetwork(const std::string& spec, const std::string& format) {
    if (spec == "off") return nullptr;
    return std::make_shared<const Network>(Network::load(spec == "on" ? "data/networks/" + format + ".txt" : spec));
}
