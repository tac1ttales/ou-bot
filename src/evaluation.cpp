#include "evaluation.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "damage.h"
#include "game_plan.h"

// ---------------------------------------------------------------- the weights

struct WeightInfo { const char* name; double byHand; };
// In the same order as enum Weight. A healthy Pokemon is worth 40 + 60 = 100 points.
static constexpr WeightInfo kInfo[] = {
    {"alive", 40}, {"hp", 60}, {"burned_attacker", -22}, {"burned", -8}, {"paralyzed", -18}, {"poisoned", -9}, {"badly_poisoned", -18},
    {"asleep", -25}, {"resting", -10}, {"frozen", -35}, {"has_item", 5},
    {"stealth_rock", -8}, {"spikes", -5}, {"toxic_spikes", -5}, {"sticky_web", -6},
    {"attack_boost", 20}, {"speed_boost", 14}, {"defense_boost", 9}, {"spdef_boost", 9}, {"lowered_evasion", -2}, {"substitute", 20},
    {"leech_seed", -14}, {"confused", -10}, {"salt_cure", -14}, {"yawn", -12}, {"encored", -8}, {"paradox", 8},
    {"reflect", 3}, {"light_screen", 3}, {"aurora_veil", 6}, {"tailwind", 4}, {"wish_coming", 12}, {"healing_wish", 20},
    {"future_sight_coming", -14}, {"can_terastallize", 45},
    {"active_hp", 0}, {"faster", 0}, {"type_advantage", 0}, {"outspeeds_team", 0}, {"last_pokemon", 0}, {"must_replace", 0},
    {"team_type_advantage", 0}, {"boost_when_healthy", 0}, {"boost_when_faster", 0},
    {"plan_duels", 0}, {"plan_answers", 0}, {"plan_late_sweep", 0}, {"plan_active_duel", 0},
    {"attack_empty", 0}, {"attack_low", 0}, {"healing_empty", 0}, {"healing_low", 0},
    {"plan_free_entry", 0}, {"plan_ready_sweep", 0}, {"plan_active_sweep", 0}, {"plan_setup", 0},
    {"weak_ones", 0}, {"weak_strike", 0}, {"weak_heals", 0}, {"weak_helps", 0}, {"weak_stuck", 0},
    {"weather_gain", 0}, {"weather_turns", 0}, {"terrain_gain", 0}, {"terrain_turns", 0}, {"weather_returns", 0}, {"terrain_returns", 0},
    {"regenerator_alive", 0}, {"regenerator_hurt", 0}, {"healer_alive", 0}, {"healer_hurt", 0}, {"hazards_stay", 0}, {"boots_help", 0},
    {"screens_for_setup", 0}, {"web_helps", 0},
    {"plan_holds", 0}, {"plan_holds_easily", 0},
    {"tied_wall", 0},
};
static_assert(sizeof kInfo / sizeof kInfo[0] == kWeights, "every weight needs a name and a number");

Weights::Weights() { for (size_t i = 0; i < kWeights; i++) points[i] = kInfo[i].byHand; }

// The weights of the plan, from the first up to and including the last.
constexpr size_t kPlanBegin = static_cast<size_t>(Weight::PlanDuels), kPlanEnd = static_cast<size_t>(Weight::PlanActiveDuel) + 1;

constexpr size_t kSacrificeBegin = static_cast<size_t>(Weight::PlanFreeEntry), kSacrificeEnd = static_cast<size_t>(Weight::WeakStuck) + 1;

static bool anyIn(const std::array<double, kWeights>& points, size_t begin, size_t end) {
    return std::any_of(points.begin() + static_cast<long>(begin), points.begin() + static_cast<long>(end), [](double p) { return p != 0; });
}
bool Weights::usesPlan() const {
    return anyIn(points, kPlanBegin, kPlanEnd) || usesSacrifices();
}
bool Weights::usesSacrifices() const { return anyIn(points, kSacrificeBegin, kSacrificeEnd); }
void Weights::dropPlan() {
    std::fill(points.begin() + kPlanBegin, points.begin() + kPlanEnd, 0.0);
    std::fill(points.begin() + kSacrificeBegin, points.begin() + kSacrificeEnd, 0.0);
    points[static_cast<size_t>(Weight::PlanHolds)] = points[static_cast<size_t>(Weight::PlanHoldsEasily)] = 0;
}
void Weights::takeSacrifices(const Weights& from) { std::copy(from.points.begin() + kSacrificeBegin, from.points.begin() + kSacrificeEnd, points.begin() + kSacrificeBegin); }

constexpr size_t kStyleBegin = static_cast<size_t>(Weight::WeatherGain);
static_assert(kStyleBegin + StyleFacts::Count == static_cast<size_t>(Weight::WebHelps) + 1, "every style fact needs a weight");

bool Weights::usesStyles() const { return std::any_of(points.begin() + kStyleBegin, points.begin() + kStyleBegin + StyleFacts::Count, [](double p) { return p != 0; }); }
void Weights::dropStyles() { std::fill(points.begin() + kStyleBegin, points.begin() + kStyleBegin + StyleFacts::Count, 0.0); }

const char* weightName(size_t index) { return kInfo[index].name; }

Weights loadWeights(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open weights " + path);
    Weights weights;
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string name;
        double points;
        if (!(words >> name) || name[0] == '#') continue;
        if (!(words >> points) || !std::isfinite(points)) throw std::runtime_error("weights line not understood: " + line);
        for (size_t i = 0; i < kWeights; i++) if (name == kInfo[i].name) weights.points[i] = points;
    }
    return weights;
}

void saveWeights(const std::string& path, const Weights& weights, const std::string& comment) {
    std::ofstream out(path);
    out << "# " << comment << "\n";
    for (size_t i = 0; i < kWeights; i++) {
        char line[80];
        std::snprintf(line, sizeof line, "%-20s %8.2f\n", kInfo[i].name, weights.points[i]);
        out << line;
    }
    if (!out.flush()) throw std::runtime_error("cannot save weights in " + path);
}

Weights chooseWeights(const std::string& spec, const std::string& format) {
    if (spec == "hand") return Weights();
    if (spec != "learned") return loadWeights(spec);
    // Your own result counts once it has been compared with the weights that came with the code. After
    // a download with newer ones, those are used until "oubot train" has held the exam between the two.
    const std::string shipped = "data/weights/" + format + ".txt", own = "training/" + format + "/best.txt", compared = "training/" + format + "/shipped.txt";
    const bool haveShipped = std::filesystem::exists(shipped);
    if (std::filesystem::exists(own) && (!haveShipped || (std::filesystem::exists(compared) && loadWeights(compared) == loadWeights(shipped)))) return loadWeights(own);
    return haveShipped ? loadWeights(shipped) : Weights();
}

std::shared_ptr<const Weights> loadLateWeights(const std::string& format) {
    const std::string path = "data/weights/" + format + "-late.txt";
    return std::filesystem::exists(path) ? std::make_shared<const Weights>(loadWeights(path)) : nullptr;
}

// ---------------------------------------------------------------- counting the points

// Two ways to use the same description of a side: add up its points, or list its features.
// add() counts something for the side, addForMon() for one Pokemon, endMon() closes that Pokemon.

// However hurt a living Pokemon is, it can still take a hit for the others.
constexpr double kLeastForMon = 25;

struct Points {
    const Weights& weights;
    double total = 0, mon = 0;
    void add(Weight w, double times) { total += weights[w] * times; }
    void addForMon(Weight w, double times) { mon += weights[w] * times; }
    void endMon() { total += std::max(mon, kLeastForMon); mon = 0; }
};

struct FeatureList {
    const Weights& weights;
    Features total{}, monFeatures{};
    double mon = 0;
    void add(Weight w, double times) { total[static_cast<size_t>(w)] += static_cast<float>(times); }
    void addForMon(Weight w, double times) { monFeatures[static_cast<size_t>(w)] += static_cast<float>(times); mon += weights[w] * times; }
    void endMon() {
        // At the minimum its details change nothing, so they teach nothing either.
        if (mon > kLeastForMon) for (size_t i = 0; i < kWeights; i++) total[i] += monFeatures[i];
        else total[static_cast<size_t>(Weight::Alive)] += static_cast<float>(kLeastForMon / std::max(1.0, weights[Weight::Alive]));
        monFeatures = {};
        mon = 0;
    }
};

// Later boosts add less than the first ones.
static double stage(int boost) {
    static constexpr double kStage[7] = {0, 1, 1.9, 2.5, 3.0, 3.3, 3.5};
    return boost >= 0 ? kStage[boost] : -kStage[-boost];
}

// The question below comes up 70 times per position, so all answers are worked out once.
class TypeAdvantages {
public:
    explicit TypeAdvantages(const Dex& dex) {
        for (int a = 0; a < n; a++) for (int b = 0; b < n; b++) for (int c = 0; c < n; c++) for (int d = 0; d < n; d++)
            table_[index(a, b, c, d)] = static_cast<int8_t>(answer(dex, {Type(a), Type(b)}, {Type(c), Type(d)}));
    }
    int operator()(const Mon& mine, const Mon& theirs) const { return table_[index(int(mine.types[0]), int(mine.types[1]), int(theirs.types[0]), int(theirs.types[1]))]; }

private:
    static constexpr int n = static_cast<int>(kTypeCount);
    static size_t index(int a, int b, int c, int d) { return static_cast<size_t>(((a * n + b) * n + c) * n + d); }
    static int answer(const Dex& dex, std::array<Type, 2> mine, std::array<Type, 2> theirs);
    std::array<int8_t, n * n * n * n> table_{};
};

// 1 when our best attack of our own type is super effective, 2 when doubly so, below 0 when resisted.
int TypeAdvantages::answer(const Dex& dex, std::array<Type, 2> mine, std::array<Type, 2> theirs) {
    double best = 0;
    for (const Type attack : mine) {
        if (attack == Type::None) continue;
        double effect = 1;
        for (const Type defend : theirs) if (defend != Type::None) effect *= dex.effectiveness(attack, defend);
        best = std::max(best, effect);
    }
    return best >= 4 ? 2 : best >= 2 ? 1 : best >= 1 ? 0 : best >= 0.5 ? -1 : -2;
}

// A Choice item allows only one move until the Pokemon leaves, so a wall can't heal and do its job.
// One that knows Trick itself can hand the item on, so it doesn't count.
static bool isTiedWall(const Dex& dex, const Mon& m) {
    if (m.item != Item::choiceband && m.item != Item::choicescarf && m.item != Item::choicespecs) return false;
    int status = 0;
    for (const MoveSlot& slot : m.moves) {
        if (slot.id < 0) continue;
        const MoveData& move = dex.move(slot.id);
        if (move.special == Special::trick || move.special == Special::switcheroo) return false;
        status += !move.damaging();
    }
    return status >= 2;
}

template <class Sink>
static void describeSide(const Dex& dex, const State& s, int side, Sink& out) {
    static const TypeAdvantages typeAdvantage(dex);      // the type chart is the same in all our formats
    const Side& me = s.sides[side];
    const Side& foe = s.sides[1 - side];
    int alive = 0, foesAlive = 0, outsped = 0;
    double teamAdvantage = 0;
    for (const Mon& m : foe.mons) foesAlive += m.alive();
    for (int i = 0; i < 6; i++) {
        const Mon& m = me.mons[i];
        if (!m.alive()) continue;
        alive++;
        out.addForMon(Weight::Alive, 1);
        out.addForMon(Weight::Hp, static_cast<double>(m.hp) / m.maxhp);
        // Some abilities turn a status into an advantage, or at least take the sting out of it.
        const Ability ab = m.ability;
        const bool likesBurn = ab == Ability::guts || ab == Ability::magicguard || ab == Ability::flareboost || ab == Ability::marvelscale || (ab == Ability::quickfeet && m.stats[SPA] >= m.stats[ATK]);
        const bool likesPoison = ab == Ability::guts || ab == Ability::magicguard || ab == Ability::poisonheal || ab == Ability::toxicboost || ab == Ability::quickfeet;
        switch (m.status) {
            case Status::Burn: if (!likesBurn) out.addForMon(m.stats[ATK] > m.stats[SPA] ? Weight::BurnedAttacker : Weight::Burned, 1); break;
            case Status::Paralysis: if (m.ability != Ability::quickfeet) out.addForMon(Weight::Paralyzed, 1); break;
            case Status::Poison: if (!likesPoison && ab != Ability::marvelscale) out.addForMon(Weight::Poisoned, 1); break;
            case Status::Toxic: if (!likesPoison) out.addForMon(Weight::BadlyPoisoned, 1); break;
            case Status::Sleep: out.addForMon(m.resting ? Weight::Resting : Weight::Asleep, 1); break;
            case Status::Freeze: out.addForMon(Weight::Frozen, 1); break;
            case Status::None: break;
        }
        if (m.item != Item::None) out.addForMon(Weight::HasItem, 1);
        // Entry hazards cost every Pokemon that still has to come in.
        if (m.item != Item::heavydutyboots && m.ability != Ability::magicguard && i != me.active) {
            const bool airborne = m.types[0] == Type::Flying || m.types[1] == Type::Flying || m.ability == Ability::levitate;
            if (me.stealthRock) out.addForMon(Weight::StealthRock, 1);
            if (!airborne) {
                out.addForMon(Weight::Spikes, me.spikes);
                out.addForMon(Weight::ToxicSpikes, me.toxicSpikes);
                out.addForMon(Weight::StickyWeb, me.stickyWeb);
            }
        }
        out.endMon();
        if (isTiedWall(dex, m)) out.add(Weight::TiedWall, 1);
        for (const MoveSlot& slot : m.moves) {
            if (slot.id < 0 || slot.pp > 3) continue;
            const MoveData& move = dex.move(slot.id);
            if (move.damaging()) {
                if (slot.pp <= 2) out.add(slot.pp <= 0 ? Weight::AttackEmpty : Weight::AttackLow, 1);
            } else if (move.has(F_HEAL)) {
                out.add(slot.pp <= 0 ? Weight::HealingEmpty : Weight::HealingLow, 1);
            }
        }
        for (const Mon& f : foe.mons) {
            if (!f.alive()) continue;
            outsped += m.stats[SPE] > f.stats[SPE];
            teamAdvantage += typeAdvantage(m, f);
        }
    }
    if (me.active >= 0 && me.mon().alive()) {
        const Mon& m = me.mon();
        const bool physical = m.stats[ATK] >= m.stats[SPA];
        // Unaware ignores the boosts of whoever it fights. They count again when it leaves.
        const bool unaware = foe.active >= 0 && foe.mon().alive() && foe.mon().ability == Ability::unaware;
        const bool breaks = m.ability == Ability::moldbreaker || m.ability == Ability::teravolt || m.ability == Ability::turboblaze;
        const double attackBoost = unaware && !breaks ? 0 : stage(me.boosts[physical ? ATK : SPA]), health = static_cast<double>(m.hp) / m.maxhp;
        out.add(Weight::AttackBoost, attackBoost);
        out.add(Weight::BoostWhenHealthy, attackBoost * health);
        out.add(Weight::SpeedBoost, stage(me.boosts[SPE]));
        if (!unaware) {
            out.add(Weight::DefenseBoost, stage(me.boosts[DEF]));
            out.add(Weight::SpDefBoost, stage(me.boosts[SPD]));
        }
        if (me.boosts[EVA] < 0) out.add(Weight::LoweredEvasion, stage(-me.boosts[EVA]));
        for (const auto& [vol, weight] : {std::pair{Vol::Substitute, Weight::Substitute}, {Vol::LeechSeed, Weight::LeechSeed}, {Vol::Confusion, Weight::Confused},
                                          {Vol::SaltCure, Weight::SaltCure}, {Vol::Yawn, Weight::Yawn}, {Vol::Encore, Weight::Encored}, {Vol::Paradox, Weight::Paradox}})
            if (me.has(vol)) out.add(weight, 1);
        out.add(Weight::ActiveHp, health);
        if (foe.active >= 0 && foe.mon().alive()) {
            const int mine = effectiveSpeed(s, side), theirs = effectiveSpeed(s, 1 - side);
            if (s.trickRoom ? mine < theirs : mine > theirs) {
                out.add(Weight::Faster, 1);
                out.add(Weight::BoostWhenFaster, attackBoost);
            }
            out.add(Weight::TypeAdvantage, typeAdvantage(m, foe.mon()));
        }
    }
    out.add(Weight::Reflect, me.reflect);          // turns left
    out.add(Weight::LightScreen, me.lightScreen);
    out.add(Weight::AuroraVeil, me.auroraVeil);
    out.add(Weight::Tailwind, me.tailwind);
    if (me.wishTurns) out.add(Weight::WishComing, 1);
    if (me.healingWish) out.add(Weight::HealingWish, 1);
    if (me.futureTurns) out.add(Weight::FutureSightComing, 1);
    // Keeping Terastallization in reserve has value. In Champions the same weight stands for a living
    // Pokemon that can still Mega Evolve.
    if (!me.gimmickUsed) {
        const bool terastallize = dex.rules().gimmick == rules::Gimmick::Terastallize;
        if (std::any_of(me.mons.begin(), me.mons.end(), [&](const Mon& m) { return terastallize ? m.teraType != Type::None : m.alive() && canMegaEvolve(dex, m); }))
            out.add(Weight::CanTerastallize, 1);
    }
    if (alive && foesAlive) {
        out.add(Weight::OutspeedsTeam, static_cast<double>(outsped) / (alive * foesAlive));
        out.add(Weight::TeamTypeAdvantage, teamAdvantage / (alive * foesAlive));
    }
    if (alive == 1) out.add(Weight::LastPokemon, 1);
    if (me.needSwitch) out.add(Weight::MustReplace, 1);
}

template <class Sink>
static void describeStyles(const GamePlan& plan, const State& s, Sink& mine, Sink& theirs) {
    const std::array<StyleFacts::Facts, 2> facts = plan.styles().look(s);
    for (size_t i = 0; i < StyleFacts::Count; i++) {
        mine.add(static_cast<Weight>(kStyleBegin + i), facts[0][i]);
        theirs.add(static_cast<Weight>(kStyleBegin + i), facts[1][i]);
    }
}

template <class Sink>
static void describePlans(const GamePlan& plan, const State& s, Sink& mine, Sink& theirs) {
    const std::array<GamePlan::Facts, 2> facts = plan.look(s);
    // A sweep is close when few Pokemon are left: 0 with two full teams, almost 1 in a duel.
    const double late = 1 - (s.sides[0].aliveCount() + s.sides[1].aliveCount()) / 12.0;
    for (int side = 0; side < 2; side++) {
        Sink& out = side == 0 ? mine : theirs;
        const GamePlan::Facts& f = facts[static_cast<size_t>(side)];
        out.add(Weight::PlanDuels, f.duels);
        out.add(Weight::PlanAnswers, f.answers);
        out.add(Weight::PlanLateSweep, f.sweep * late);
        out.add(Weight::PlanActiveDuel, f.activeDuel);
        out.add(Weight::PlanHolds, f.holds);
        out.add(Weight::PlanHoldsEasily, f.holdsEasily);
        out.add(Weight::PlanFreeEntry, f.freeEntry);
        out.add(Weight::PlanReadySweep, f.readySweep);
        out.add(Weight::PlanActiveSweep, f.activeSweep);
        out.add(Weight::PlanSetup, f.setup);
        out.add(Weight::WeakOnes, f.weak);
        out.add(Weight::WeakStrike, f.weakStrike);
        out.add(Weight::WeakHeals, f.weakHeals);
        out.add(Weight::WeakHelps, f.weakHelps);
        out.add(Weight::WeakStuck, f.weakStuck);
    }
}

double evaluate(const Dex& dex, const State& s, const Weights& weights, double scale, const GamePlan* plan) {
    if (s.over()) return s.result();
    Points mine{weights}, theirs{weights};
    describeSide(dex, s, 0, mine);
    describeSide(dex, s, 1, theirs);
    if (plan) describePlans(*plan, s, mine, theirs);
    if (plan && weights.usesStyles()) describeStyles(*plan, s, mine, theirs);
    return 1.0 / (1.0 + std::exp(-(mine.total - theirs.total) / scale));
}

Features featuresOf(const Dex& dex, const State& s, const Weights& weights, const GamePlan* plan) {
    FeatureList mine{weights}, theirs{weights};
    describeSide(dex, s, 0, mine);
    describeSide(dex, s, 1, theirs);
    if (plan) describePlans(*plan, s, mine, theirs);
    if (plan) describeStyles(*plan, s, mine, theirs);
    for (size_t i = 0; i < kWeights; i++) mine.total[i] -= theirs.total[i];
    return mine.total;
}

double pointsOfSide(const Dex& dex, const State& s, int side, const Weights& weights) {
    Points points{weights};
    describeSide(dex, s, side, points);
    return points.total;
}

Features featuresOfSide(const Dex& dex, const State& s, int side, const Weights& weights) {
    FeatureList list{weights};
    describeSide(dex, s, side, list);
    return list.total;
}

// The extra points for single Pokemon.
static double valueOfPokemon(const State& s, size_t side, const TeamJudge& judge) {
    double total = 0;
    for (const Mon& m : s.sides[side].mons) {
        if (!m.alive()) continue;
        const TeamJudge::Value& v = judge.species[side][static_cast<size_t>(m.species)];
        total += v.alive + v.hp * m.hp / m.maxhp;
    }
    return total;
}

double evaluate(const Dex& dex, const State& s, const TeamJudge& judge, double scale, const GamePlan* plan) {
    if (s.over()) return s.result();
    Points mine{judge.ours}, theirs{judge.theirs};
    describeSide(dex, s, 0, mine);
    describeSide(dex, s, 1, theirs);
    if (plan) describePlans(*plan, s, mine, theirs);
    if (plan && (judge.ours.usesStyles() || judge.theirs.usesStyles())) describeStyles(*plan, s, mine, theirs);
    return 1.0 / (1.0 + std::exp(-(mine.total + valueOfPokemon(s, 0, judge) - theirs.total - valueOfPokemon(s, 1, judge)) / scale));
}

std::array<Features, 2> featuresOfSides(const Dex& dex, const State& s, const Weights& weights, const GamePlan* plan) {
    FeatureList mine{weights}, theirs{weights};
    describeSide(dex, s, 0, mine);
    describeSide(dex, s, 1, theirs);
    if (plan) describePlans(*plan, s, mine, theirs);
    if (plan) describeStyles(*plan, s, mine, theirs);
    return {mine.total, theirs.total};
}

static std::array<SideSummary, 2> summarizeWith(const Dex& dex, const State& s, const Weights& ours, const Weights& other, const GamePlan* plan) {
    struct Sink : Points {
        SideSummary& out;
        void add(Weight w, double times) { Points::add(w, times); out.facts[static_cast<size_t>(w)] += static_cast<float>(times); }
    };
    std::array<SideSummary, 2> out;
    Sink mine{{ours}, out[0]}, theirs{{other}, out[1]};
    describeSide(dex, s, 0, mine);
    describeSide(dex, s, 1, theirs);
    if (plan) describePlans(*plan, s, mine, theirs);
    if (plan && (ours.usesStyles() || other.usesStyles())) describeStyles(*plan, s, mine, theirs);
    out[0].points = mine.total;
    out[1].points = theirs.total;
    return out;
}

std::array<SideSummary, 2> summarize(const Dex& dex, const State& s, const Weights& weights, const GamePlan* plan) { return summarizeWith(dex, s, weights, weights, plan); }

std::array<SideSummary, 2> summarize(const Dex& dex, const State& s, const TeamJudge& judge, const GamePlan* plan) {
    auto out = summarizeWith(dex, s, judge.ours, judge.theirs, plan);
    for (size_t side = 0; side < 2; side++) out[side].points += valueOfPokemon(s, side, judge);
    return out;
}
