#include "search.h"

#include <chrono>
#include <cmath>
#include <thread>

// ---------------------------------------------------------------- evaluation

// Points for one side's position. The numbers are hand-picked: a healthy
// Pokemon is worth 100, everything else is a fraction of that.
static double sideScore(const State& s, int side, double teraReserve) {
    const Side& me = s.sides[side];
    double score = 0;
    for (int i = 0; i < 6; i++) {
        const Mon& m = me.mons[i];
        if (!m.alive()) continue;
        double value = 40 + 60.0 * m.hp / m.maxhp;
        const bool likesStatus = m.ability == Ability::guts || m.ability == Ability::poisonheal || m.ability == Ability::magicguard;
        switch (m.status) {
            case Status::Burn: if (!likesStatus) value -= m.stats[ATK] > m.stats[SPA] ? 22 : 8; break;
            case Status::Paralysis: value -= 18; break;
            case Status::Poison: if (!likesStatus) value -= 9; break;
            case Status::Toxic: if (!likesStatus) value -= 18; break;
            case Status::Sleep: value -= m.resting ? 10 : 25; break;
            case Status::Freeze: value -= 35; break;
            case Status::None: break;
        }
        if (m.item != Item::None) value += 5;
        // Entry hazards cost every Pokemon that still has to come in.
        if (m.item != Item::heavydutyboots && m.ability != Ability::magicguard && i != me.active) {
            const bool airborne = m.types[0] == Type::Flying || m.types[1] == Type::Flying || m.ability == Ability::levitate;
            if (me.stealthRock) value -= 8;
            if (!airborne) value -= 5 * me.spikes + 5 * me.toxicSpikes + 6 * me.stickyWeb;
        }
        score += std::max(value, 25.0);
    }
    if (me.active >= 0 && me.mon().alive()) {
        static constexpr double kStage[7] = {0, 1, 1.9, 2.5, 3.0, 3.3, 3.5};
        auto stage = [](int b) { return b >= 0 ? kStage[b] : -kStage[-b]; };
        const Mon& m = me.mon();
        const bool physical = m.stats[ATK] >= m.stats[SPA];
        score += stage(me.boosts[physical ? ATK : SPA]) * 20 + stage(me.boosts[SPE]) * 14 + stage(me.boosts[DEF]) * 9 + stage(me.boosts[SPD]) * 9;
        score -= stage(me.boosts[EVA] < 0 ? -me.boosts[EVA] : 0) * 2;
        if (me.has(Vol::Substitute)) score += 20;
        if (me.has(Vol::LeechSeed)) score -= 14;
        if (me.has(Vol::Confusion)) score -= 10;
        if (me.has(Vol::SaltCure)) score -= 14;
        if (me.has(Vol::Yawn)) score -= 12;
        if (me.has(Vol::Encore)) score -= 8;
        if (me.has(Vol::Paradox)) score += 8;
    }
    score += 3.0 * me.reflect + 3.0 * me.lightScreen + 6.0 * me.auroraVeil + 4.0 * me.tailwind;
    if (me.wishTurns) score += 12;
    if (me.healingWish) score += 20;
    if (me.futureTurns) score -= 14;
    // Keeping Terastallization in reserve has value. Mega Evolution has nothing to wait for.
    if (!me.gimmickUsed && std::any_of(me.mons.begin(), me.mons.end(), [](const Mon& m) { return m.teraType != Type::None; })) score += teraReserve;
    return score;
}

double evaluate(const State& s, double scale, double teraReserve) {
    if (s.over()) return s.result();
    return 1.0 / (1.0 + std::exp(-(sideScore(s, 0, teraReserve) - sideScore(s, 1, teraReserve)) / scale));
}

// ---------------------------------------------------------------- tree

namespace {

struct Arm {
    int visits = 0;
    double total = 0;   // from that side's point of view
};

struct Node {
    std::array<std::array<Arm, Choice::kCodes>, 2> arms{};
    std::vector<std::pair<uint16_t, int>> children;   // joint choice -> node index

    int child(uint16_t key) const {
        for (const auto& [k, index] : children) if (k == key) return index;
        return -1;
    }
};

class Tree {
public:
    Tree(const Simulator& sim, const State& root, const SearchOptions& options, const ChoiceList& expected) : sim_(sim), root_(root), expected_(expected), exploration_(options.exploration), scale_(options.evalScale), teraReserve_(options.teraReserve) {
        for (Choice c : options.rootChoices) if (allowed_.count < 14) allowed_.add(c);
        nodes_.reserve(20000);
        nodes_.emplace_back();
    }

    void iterate(Rng& rng) {
        State s = root_;
        path_.clear();
        int node = 0;
        double value;
        while (true) {
            if (s.over() || path_.size() >= 60) { value = evaluate(s, scale_, teraReserve_); break; }
            // Dice rolls can lead to different legal moves in the same node, so the
            // options are recomputed on every visit ("open loop" search).
            const Choice a = select(nodes_[node], node == 0 && allowed_.count ? allowed_ : sim_.legalChoices(s, 0), 0),
                         b = select(nodes_[node], node == 0 && expected_.count ? expected_ : sim_.legalChoices(s, 1), 1);
            path_.push_back({node, a.code, b.code});
            sim_.step(s, a, b, rng);
            const uint16_t key = static_cast<uint16_t>(a.code << 8 | b.code);
            const int next = nodes_[node].child(key);
            if (next < 0) {
                const int created = static_cast<int>(nodes_.size());
                nodes_[node].children.push_back({key, created});
                nodes_.emplace_back();
                value = evaluate(s, scale_, teraReserve_);
                break;
            }
            node = next;
        }
        for (const Step& step : path_) {
            Arm& a = nodes_[step.node].arms[0][step.a];
            Arm& b = nodes_[step.node].arms[1][step.b];
            a.visits++;
            a.total += value;
            b.visits++;
            b.total += 1 - value;
        }
        iterations_++;
    }

    const std::array<Arm, Choice::kCodes>& rootArms() const { return nodes_[0].arms[0]; }
    long iterations() const { return iterations_; }

private:
    struct Step { int node; uint8_t a, b; };

    // UCB1: prefer options that did well, plus a bonus for rarely tried ones.
    Choice select(const Node& node, const ChoiceList& options, int side) const {
        if (options.count == 1) return options.list[0];
        const auto& arms = node.arms[side];
        int total = 0;
        for (Choice c : options) {
            if (arms[c.code].visits == 0) return c;
            total += arms[c.code].visits;
        }
        const double logTotal = std::log(total);
        Choice best = options.list[0];
        double bestScore = -1;
        for (Choice c : options) {
            const Arm& arm = arms[c.code];
            const double score = arm.total / arm.visits + exploration_ * std::sqrt(logTotal / arm.visits);
            if (score > bestScore) { bestScore = score; best = c; }
        }
        return best;
    }

    const Simulator& sim_;
    State root_;
    ChoiceList allowed_, expected_;
    double exploration_;
    double scale_, teraReserve_;
    std::vector<Node> nodes_;
    std::vector<Step> path_;
    long iterations_ = 0;
};

struct Tally {
    std::array<double, Choice::kCodes> share{}, value{};
    long iterations = 0;
    int worlds = 0;
};

}  // namespace

SearchResult search(const Simulator& sim, const WorldSampler& sample, const SearchOptions& options) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    std::vector<Tally> tallies(options.threads);

    auto worker = [&](int id) {
        Rng rng(options.seed * 1000003 + id * 7919 + 1);
        Tally& tally = tallies[id];
        for (int w = 0; w < options.worldsPerThread; w++) {
            const State world = sample(rng);
            Tree tree(sim, world, options, options.expected ? options.expected(world, sim.legalChoices(world, 1), rng) : ChoiceList{});
            const auto deadline = start + std::chrono::microseconds(1000LL * options.milliseconds * (w + 1) / options.worldsPerThread);
            while (options.iterations ? tree.iterations() < options.iterations : Clock::now() < deadline)
                for (int i = 0; i < 64; i++) tree.iterate(rng);
            for (int c = 0; c < Choice::kCodes; c++) {
                const Arm& arm = tree.rootArms()[c];
                if (!arm.visits) continue;
                const double share = static_cast<double>(arm.visits) / tree.iterations();
                tally.share[c] += share;
                tally.value[c] += share * arm.total / arm.visits;
            }
            tally.iterations += tree.iterations();
            tally.worlds++;
        }
    };
    std::vector<std::thread> threads;
    for (int i = 1; i < options.threads; i++) threads.emplace_back(worker, i);
    worker(0);
    for (std::thread& t : threads) t.join();

    Tally sum;
    for (const Tally& t : tallies) {
        for (int c = 0; c < Choice::kCodes; c++) { sum.share[c] += t.share[c]; sum.value[c] += t.value[c]; }
        sum.iterations += t.iterations;
        sum.worlds += t.worlds;
    }
    SearchResult result;
    result.iterations = sum.iterations;
    result.worlds = sum.worlds;
    for (int c = 0; c < Choice::kCodes; c++)
        if (sum.share[c] > 0)
            result.actions.push_back({Choice{static_cast<uint8_t>(c)}, sum.share[c] / std::max(1, sum.worlds), sum.value[c] / sum.share[c]});
    std::sort(result.actions.begin(), result.actions.end(), [](const ActionResult& a, const ActionResult& b) { return a.share > b.share; });
    return result;
}
