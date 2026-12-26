#include "search.h"

#include "human_model.h"

#include <chrono>
#include <cmath>
#include <thread>

#include "damage.h"
#include "game_plan.h"

Kind kindOf(const Dex& dex, const Side& side, Choice choice) {
    if (choice.isSwitch()) return Kind::Switch;
    if (choice.gimmick()) return Kind::Gimmick;
    if (!choice.isMove() || choice.code == Choice::kStruggle || side.active < 0) return Kind::Attack;
    const int move = side.mon().moves[choice.slot()].id;
    return move >= 0 && !dex.move(move).damaging() ? Kind::Status : Kind::Attack;
}

// ---------------------------------------------------------------- tree

namespace {

struct Arm {
    float visits = 0;   // not always whole: see truthBelief
    float total = 0;    // from that side's point of view
};
using Arms = std::array<Arm, Choice::kCodes>;

// What one player has tried in one node, with one version of their team.
struct Stats {
    Arms arms{};
    int visits = 0;
    int shared = -1;    // where the statistics of all versions together are, -1 = there is only one
    int guide = -1;     // where the chances from SearchOptions::guide are stored, -1 = not asked yet
};

// All versions of a team together, by what a choice is instead of where it is in the list: the six
// switches, passing, Struggle, 20 places for moves, and 36 for moves together with a Tera type. Now and
// then two of them get the same place, which only makes this a little less precise.
using SharedArms = std::array<Arm, 64>;

struct Node {
    // Where the statistics of each player are, for each version of that player's team. A player
    // knows their own team, but not which version the other one has. -1 = not visited yet.
    std::array<std::array<int, kMaxVersions>, 2> stats;
    std::array<int, 2> shared{-1, -1};
    int parent = -1;    // the node before this one
    uint64_t key = 0;   // what both players saw on the way here

    Node() { for (auto& side : stats) side.fill(-1); }
};

// Whether judging with these weights needs a GamePlan.
bool looksAhead(const Weights& w) { return w.usesPlan() || w.usesStyles(); }

class Tree {
public:
    // theirs: positions that only differ in the opponent's hidden sets.
    Tree(const Simulator& sim, const std::vector<State>& theirs, const SearchOptions& options, Rng& rng) : sim_(sim), exploration_(options.exploration), scale_(options.evalScale), weights_(options.weights), careless_(options.theirCareless), temperature_(options.theirTemperature), truthTries_(options.truthTries), lean_(options.theirLean), options_(options) {
        for (Choice c : options.rootChoices) if (allowed_.count < 14) allowed_.add(c);
        roots_ = theirs;
        both_.resize(theirs.size());
        person_.resize(theirs.size());
        // What we expect of the opponent depends on the sets they have in each version.
        for (const State& world : theirs) {
            const ChoiceList choices = sim.legalChoices(world, 1);
            expected_.push_back(options.expected ? options.expected(world, choices, rng) : ChoiceList{});
            usual_.push_back(careless_ > 0 && options.people ? options.people(world, 1, choices, options.theirRating) : std::vector<double>{});
            bold_.push_back(options.theirBold);
            if (options.theirBold > 0 && world.sides[1].active >= 0) {
                // In human replays, bold predictions come mostly from players who could be knocked out.
                double danger = 0;
                for (const ChoiceVector& x : describeChoices(sim_, world, 1, choices)) danger = std::max<double>(danger, x[CF_leavesDanger]);
                bold_.back() = std::min(0.5, options.theirBold * (danger >= 1 ? 2.5 : 0.5));
            }
            if (options.judgeFor) judges_.push_back(options.judgeFor(world, options.team));
            else if (looksAhead(weights_) || (options.team && (looksAhead(options.team->ours) || looksAhead(options.team->theirs)))) plans_.emplace_back(sim.dex(), world, options.planPriority, weights_.usesSacrifices(), options.planFields);
        }
        // Mixed once here, so that judging a position takes no longer than before.
        if (options.lateWeights && !options.team)
            for (int alive = 0; alive <= 12; alive++) {
                Weights& mixed = byAlive_.emplace_back(weights_);
                for (size_t i = 0; i < kWeights; i++) mixed.points[i] += lateShare(alive) * (options.lateWeights->points[i] - weights_.points[i]);
                if (!weights_.usesPlan()) mixed.dropPlan();
                if (!weights_.usesStyles()) mixed.dropStyles();
            }
        if (options.disguise) for (int i = 0; i < std::min(options.disguises, kMaxVersions - 1); i++) disguises_.push_back(options.disguise(theirs[0], rng).sides[0]);
        // The real team is tried more often than the opponent would expect it, because only those
        // tries tell us what to do. Counting them for less in the opponent's statistics evens it out.
        const double belief = options.truthBelief;
        if (!disguises_.empty()) truthWeight_ = belief * (1 - truthTries_) / ((1 - belief) * truthTries_);
        nodes_.reserve(20000);
        stats_.reserve(40000);
        nodes_.emplace_back();
    }

    void iterate(Rng& rng) {
        const int them = roots_.size() > 1 ? rng.below(static_cast<int>(roots_.size())) : 0;
        const int us = !disguises_.empty() && rng.unit() >= truthTries_ ? 1 + rng.below(static_cast<int>(disguises_.size())) : 0;
        const std::array<int, 2> version{us, them};
        const bool secrets = roots_.size() > 1 || !disguises_.empty();
        State s = roots_[static_cast<size_t>(them)];
        if (us) s.sides[0] = disguises_[static_cast<size_t>(us - 1)];
        path_.clear();
        int node = 0;
        double value;
        while (true) {
            if (s.over() || path_.size() >= 60) { value = judge(s, them, rng); break; }
            const int mine = statsOf(node, 0, version[0], s.sides[0].active), yours = statsOf(node, 1, version[1], s.sides[1].active);
            const ChoiceList& expected = expected_[static_cast<size_t>(them)];
            // Dice rolls can lead to different legal moves in the same node, so the
            // options are recomputed on every visit ("open loop" search).
            const ChoiceList ours = node == 0 && !us && allowed_.count ? allowed_ : sim_.legalChoices(s, 0),
                             theirs = node == 0 && expected.count ? expected : sim_.legalChoices(s, 1);
            visit(stats_[mine], s, 0, ours, node == 0);
            visit(stats_[yours], s, 1, theirs, node == 0);
            const Choice a = select(stats_[mine], s, 0, ours),
                         b = node == 0 && careless_ > 0 && rng.unit() < careless_ ? carelessChoice(static_cast<size_t>(them), s, stats_[yours].arms, rng)
                             : node == 0 && bold_[static_cast<size_t>(them)] > 0 && rng.unit() < bold_[static_cast<size_t>(them)] ? boldChoice(stats_[mine], stats_[yours], s, them, sim_.legalChoices(s, 1), rng)
                             : select(stats_[yours], s, 1, theirs);
            path_.push_back({mine, yours, a.code, b.code, placeOf(s.sides[0], s.sides[0].active, a), placeOf(s.sides[1], s.sides[1].active, b)});
            uint64_t key = static_cast<uint64_t>(a.code) << 8 | b.code;
            if (secrets) {
                const uint64_t actions = seenAction(s, 0, a) << 16 | seenAction(s, 1, b);
                const std::array<Before, 2> before{lookAt(s.sides[0]), lookAt(s.sides[1])};
                sim_.step(s, a, b, rng);
                key = actions << 32 | static_cast<uint64_t>(shownItem(before[0], s.sides[0], a)) << 16 | shownItem(before[1], s.sides[1], b);
            } else {
                sim_.step(s, a, b, rng);
            }
            const int next = child(node, key);
            if (next < 0) {
                addChild(node, key);
                value = judge(s, them, rng);
                break;
            }
            node = next;
        }
        // This guess at their team has nothing left to play. That should not happen, but a wrong
        // guess must never stop the bot.
        if (path_.empty()) { iterations_++; return; }
        const float weight = us ? 1 : static_cast<float>(truthWeight_);
        for (const Step& step : path_) {
            Arm& a = stats_[step.ours].arms[step.a];
            Arm& b = stats_[step.theirs].arms[step.b];
            a.visits++;
            a.total += static_cast<float>(value);
            b.visits += weight;
            b.total += weight * static_cast<float>(1 - value);
            if (const int all = stats_[step.ours].shared; all >= 0) {
                Arm& arm = shared_[all][step.placeA];
                arm.visits++;
                arm.total += static_cast<float>(value);
            }
            if (const int all = stats_[step.theirs].shared; all >= 0) {
                Arm& arm = shared_[all][step.placeB];
                arm.visits += weight;
                arm.total += weight * static_cast<float>(1 - value);
            }
        }
        if (!us) {
            Arm& both = both_[static_cast<size_t>(them)][path_[0].b][path_[0].a];
            both.visits++;
            both.total += static_cast<float>(1 - value);
            trueIterations_++;
        }
        iterations_++;
    }

    // What we would do with our real team, and what the opponent would do with version i of theirs.
    Arms ourArms() const { return rootArms(0, 0); }
    Arms theirArms(int i) const { return rootArms(1, i); }
    long iterations() const { return iterations_; }
    long trueIterations() const { return trueIterations_; }

    // Their win chance now when they choose b and we choose a, with version i of their team. Rarely
    // tried pairs lean on what b is worth in general.
    double against(int i, int b, int a) const { return against(i, rootArms(1, i)[static_cast<size_t>(b)], b, a); }

private:
    struct Step { int ours, theirs; uint8_t a, b, placeA, placeB; };

    static constexpr int kAskAfter = 16;

    double against(int i, const Arm& all, int b, int a) const {
        constexpr double kDoubt = 6;
        const Arm& pair = both_[static_cast<size_t>(i)][static_cast<size_t>(b)][static_cast<size_t>(a)];
        const double usual = all.visits ? all.total / all.visits : 0.5;
        return (pair.total + kDoubt * usual) / (pair.visits + kDoubt);
    }

    double judge(const State& s, int them, Rng& rng) const {
        if (options_.playOut <= 0 || s.over() || s.sides[0].aliveCount() + s.sides[1].aliveCount() > options_.playOut) return judge(s, them);
        State later = s;
        for (int turn = 0; turn < options_.playTurns && !later.over(); turn++) {
            const Choice a = quickChoice(later, 0, rng), b = quickChoice(later, 1, rng);
            sim_.step(later, a, b, rng);
        }
        return options_.playShare * judge(later, them) + (1 - options_.playShare) * judge(s, them);
    }

    // A sensible choice without searching: usually an attack that hurts, now and then something else.
    Choice quickChoice(const State& s, int side, Rng& rng) const {
        const ChoiceList options = sim_.legalChoices(s, side);
        if (options.count == 1) return options.list[0];
        const Side &me = s.sides[side], &foe = s.sides[1 - side];
        const bool fighting = me.active >= 0 && me.mon().alive() && foe.active >= 0 && foe.mon().alive();
        std::array<double, 16> weight{};
        double total = 0;
        for (int i = 0; i < options.count; i++) {
            const Choice c = options.list[i];
            double w = 1;
            if (fighting && c.isSwitch()) w = 0.4;
            else if (fighting && c.isMove() && c.code != Choice::kStruggle) {
                const MoveData& move = sim_.dex().move(me.mon().moves[c.slot()].id);
                if (move.damaging()) {
                    const double share = std::min(1.0, calcDamage(sim_.dex(), s, side, move).at(92) / static_cast<double>(foe.mon().hp));
                    w = 0.05 + 12 * share * share * (move.accuracy > 0 ? std::min(1.0, move.accuracy / 100.0) : 1);
                }
                if (c.gimmick()) w *= 0.3;
            }
            total += weight[static_cast<size_t>(i)] = w;
        }
        double left = rng.unit() * total;
        for (int i = 0; i + 1 < options.count; i++) if ((left -= weight[static_cast<size_t>(i)]) < 0) return options.list[i];
        return options.list[options.count - 1];
    }

    double judge(const State& s, int them) const {
        if (s.over()) return s.result();
        if (!judges_.empty()) return judges_[static_cast<size_t>(them)](s);
        const GamePlan* plan = plans_.empty() ? nullptr : &plans_[static_cast<size_t>(them)];
        return options_.team ? evaluate(sim_.dex(), s, *options_.team, scale_, plan) : evaluate(sim_.dex(), s, byAlive_.empty() ? weights_ : byAlive_[static_cast<size_t>(s.sides[0].aliveCount() + s.sides[1].aliveCount())], scale_, plan);
    }

    // Finds the next node in a hash table: parent and key together say where to look first, and
    // a taken place means looking one further. Much faster than a list of children per node.
    size_t slotOf(int parent, uint64_t key) const {
        size_t slot = ((key + static_cast<uint64_t>(parent) * 0xC2B2AE3D27D4EB4Full) * 0x9E3779B97F4A7C15ull) >> 32 & (table_.size() - 1);
        while (table_[slot] >= 0 && (nodes_[static_cast<size_t>(table_[slot])].parent != parent || nodes_[static_cast<size_t>(table_[slot])].key != key))
            slot = (slot + 1) & (table_.size() - 1);
        return slot;
    }
    int child(int parent, uint64_t key) const { return table_[slotOf(parent, key)]; }
    void addChild(int parent, uint64_t key) {
        if (nodes_.size() * 2 > table_.size()) {          // half full: make a table twice as large
            table_.assign(table_.size() * 2, -1);
            for (size_t i = 1; i < nodes_.size(); i++) table_[slotOf(nodes_[i].parent, nodes_[i].key)] = static_cast<int>(i);
        }
        const size_t slot = slotOf(parent, key);
        table_[slot] = static_cast<int>(nodes_.size());
        nodes_.emplace_back();
        nodes_.back().parent = parent;
        nodes_.back().key = key;
    }

    Arms rootArms(int side, int version) const {
        const int at = nodes_[0].stats[side][version];
        return at < 0 ? Arms{} : stats_[at].arms;
    }

    int statsOf(int node, int side, int version, int active) {
        int& at = nodes_[node].stats[side][version];
        if (at >= 0) return at;
        at = static_cast<int>(stats_.size());
        stats_.emplace_back();
        if (side == 0 ? disguises_.empty() : roots_.size() < 2) return at;
        int& all = nodes_[node].shared[side];
        if (all < 0) {   // from the second version on there is something to share
            for (int v = 0; v < kMaxVersions && all < 0; v++) {
                const int first = nodes_[node].stats[side][v];
                if (v == version || first < 0) continue;
                all = static_cast<int>(shared_.size());
                SharedArms& arms = shared_.emplace_back();
                const Side& team = side ? roots_[static_cast<size_t>(v)].sides[1] : v ? disguises_[static_cast<size_t>(v - 1)] : roots_[0].sides[0];
                for (int c = 0; c < Choice::kCodes; c++) {
                    const Arm& arm = stats_[first].arms[c];
                    if (!arm.visits) continue;
                    Arm& to = arms[placeOf(team, active, Choice{static_cast<uint8_t>(c)})];
                    to.visits += arm.visits;
                    to.total += arm.total;
                }
                stats_[first].shared = all;
            }
        }
        stats_[at].shared = all;
        return at;
    }

    // Asking the guide takes longer than a step of the search, so only for positions we visit often.
    void visit(Stats& stats, const State& s, int side, const ChoiceList& options, bool first) {
        if (++stats.visits != (first ? 1 : kAskAfter) || options_.guideWeight <= 0 || options.count < 2) return;
        const std::vector<double> chances = options_.guide(s, side, options);
        std::array<float, Choice::kCodes> byCode{};
        for (int i = 0; i < options.count; i++) byCode[options.list[i].code] = static_cast<float>(chances[static_cast<size_t>(i)]);
        stats.guide = static_cast<int>(guides_.size());
        guides_.push_back(byCode);
    }

    // What the other player sees of a choice: the name of the move and not its place in our list,
    // and the type when it Terastallizes.
    uint64_t seenAction(const State& s, int side, Choice c) const {
        if (!c.isMove() || c.code == Choice::kStruggle || s.sides[side].active < 0) return 0xff00u | c.code;
        const Mon& mon = s.sides[side].mon();
        return static_cast<uint64_t>(mon.moves[c.slot()].id + 1) | (c.gimmick() ? static_cast<uint64_t>(mon.teraType) + 1 : 0) << 11;
    }

    // Where a choice goes in SharedArms.
    static uint8_t placeOf(const Side& side, int active, Choice c) {
        if (c.isSwitch()) return static_cast<uint8_t>(c.slot());
        if (!c.isMove() || c.code == Choice::kStruggle || active < 0) return c.isMove() ? 7 : 6;
        const uint32_t id = static_cast<uint32_t>(side.mons[active].moves[c.slot()].id + 1);
        if (!c.gimmick()) return static_cast<uint8_t>(8 + (id * 2654435761u >> 16) % 20);
        // Steel may save it where Dark does nothing, so versions with another Tera type have nothing to teach.
        const uint32_t type = static_cast<uint32_t>(side.mons[active].teraType);
        return static_cast<uint8_t>(28 + ((id * 32 + type) * 2654435761u >> 16) % 36);
    }

    struct Before { int active = -1; Item item = Item::None; bool hurt = false; };
    static Before lookAt(const Side& side) {
        if (side.active < 0) return {};
        return {side.active, side.mon().item, side.mon().hp < side.mon().maxhp};
    }

    // The item that Showdown's log names in this turn, or 0. Only the common ways to show one.
    uint16_t shownItem(const Before& before, const Side& now, Choice c) const {
        if (now.active < 0) return 0;
        const Mon& mon = now.mon();
        const auto shows = [](Item item) { return static_cast<uint16_t>(static_cast<int>(item) + 1); };
        if (before.active != now.active) return now.stealthRock && mon.item == Item::heavydutyboots ? shows(mon.item) : uint16_t{0};   // no damage on entry
        if (before.item != mon.item) return shows(before.item);                                     // used up or knocked off
        const bool hurt = before.hurt || mon.hp < mon.maxhp;
        if ((mon.item == Item::leftovers || mon.item == Item::blacksludge) && hurt && mon.alive()) return shows(mon.item);
        if (mon.item == Item::lifeorb && c.isMove() && c.code != Choice::kStruggle && sim_.dex().move(mon.moves[c.slot()].id).damaging()) return shows(mon.item);
        return 0;
    }

    // Their choice now as a person might make it: usually a good one, sometimes not. The chances follow the
    // win chances, which hardly move from one try to the next, so they are only worked out now and then.
    Choice carelessChoice(size_t version, const State& s, const Arms& arms, Rng& rng) {
        Careless& now = person_[version];
        const std::vector<double>& usual = usual_[version];
        if (!now.options.count) now.options = sim_.legalChoices(s, 1);
        if (now.left-- <= 0) {
            std::vector<double> values;
            double best = 0;
            for (Choice c : now.options) {
                const Arm& arm = arms[c.code];
                if (!arm.visits) { now.left = 0; return c; }
                values.push_back(arm.total / arm.visits);
                best = std::max(best, values.back());
            }
            std::vector<double> chances;
            if (usual.size() == values.size()) chances = personChances(usual, values, temperature_);
            else for (double value : values) chances.push_back(std::exp((value - best) / temperature_));
            double total = 0;
            for (size_t i = 0; i < chances.size(); i++) now.upTo[i] = total += lean_[static_cast<size_t>(kindOf(sim_.dex(), s.sides[1], now.options.list[i]))] * chances[i];
            now.left = 16;
        }
        const size_t last = static_cast<size_t>(now.options.count - 1);
        const double at = rng.unit() * now.upTo[last];
        for (size_t i = 0; i < last; i++) if (at < now.upTo[i]) return now.options.list[i];
        return now.options.list[last];
    }

    // The best option against one choice of ours that they might expect.
    Choice boldChoice(const Stats& mine, const Stats& yours, const State& s, int them, const ChoiceList& options, Rng& rng) const {
        const Arms& ours = mine.arms;
        const double tries = mine.visits - 1;
        double total = 0;
        for (const Arm& arm : ours) if (arm.visits >= kPlausible * tries) total += arm.visits;
        double left = rng.unit() * total;
        int predicted = -1;
        for (int a = 0; a < Choice::kCodes; a++) {
            if (!ours[static_cast<size_t>(a)].visits || ours[static_cast<size_t>(a)].visits < kPlausible * tries) continue;
            predicted = a;
            if ((left -= ours[static_cast<size_t>(a)].visits) < 0) break;
        }
        if (predicted < 0) return select(yours, s, 1, options);
        Choice best = options.list[0];
        double most = -1;
        for (Choice c : options) {
            if (!yours.arms[c.code].visits) return c;
            const double value = against(them, yours.arms[c.code], c.code, predicted);
            if (value > most) { most = value; best = c; }
        }
        return best;
    }

    // UCB1: prefer options that did well, plus a bonus for rarely tried ones.
    Choice select(const Stats& stats, const State& s, int side, const ChoiceList& options) const {
        if (options.count == 1) return options.list[0];
        const Arms& arms = stats.arms;
        if (stats.guide >= 0 && stats.shared < 0) return selectGuided(arms, guides_[static_cast<size_t>(stats.guide)], options);
        if (stats.shared >= 0) return selectShared(arms, shared_[static_cast<size_t>(stats.shared)], stats.guide, s, side, options);
        double total = 0;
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

    // The same for a team with several versions. Each version learns from the others too, because
    // most choices are about as good whatever the rest of the set is: up to `borrow` of their
    // tries count as our own. The more this version was tried itself, the less that matters.
    Choice selectShared(const Arms& arms, const SharedArms& all, int guide, const State& s, int side, const ChoiceList& options) const {
        std::array<double, 14> tries{}, mean{};
        double total = 0, sum = 0;
        for (int i = 0; i < options.count; i++) {
            const Arm& own = arms[options.list[i].code];
            const Arm& shared = all[placeOf(s.sides[side], s.sides[side].active, options.list[i])];
            const double others = shared.visits - own.visits;
            const double borrowed = others > 0.01 ? std::min(others, options_.borrow) : 0;
            tries[i] = own.visits + borrowed;
            if (tries[i] <= 0 && guide < 0) return options.list[i];
            const double won = own.total + (borrowed > 0 ? borrowed * std::clamp((shared.total - own.total) / others, 0.0, 1.0) : 0);
            if (tries[i] > 0) mean[i] = won / tries[i];
            total += tries[i];
            sum += won;
        }
        if (guide >= 0) {   // the rule of selectGuided
            const auto& chances = guides_[static_cast<size_t>(guide)];
            const double average = total > 0 ? sum / total : 0.5, root = std::sqrt(total + 1);
            int best = 0;
            double bestScore = -1;
            for (int i = 0; i < options.count; i++) {
                const double chance = std::max(chances[options.list[i].code], 0.01f);
                const double score = (tries[i] > 0 ? mean[i] : average) + options_.guideWeight * chance * root / (1 + tries[i]);
                if (score > bestScore) { bestScore = score; best = i; }
            }
            return options.list[best];
        }
        const double logTotal = std::log(std::max(1.0, total));
        int best = 0;
        double bestScore = -1;
        for (int i = 0; i < options.count; i++) {
            const double score = mean[i] + exploration_ * std::sqrt(logTotal / tries[i]);
            if (score > bestScore) { bestScore = score; best = i; }
        }
        return options.list[best];
    }

    // PUCT, the rule of AlphaZero: the bonus for trying something is in proportion to its chance.
    // An untried choice counts as average, so an unlikely one may never be tried at all.
    Choice selectGuided(const Arms& arms, const std::array<float, Choice::kCodes>& guide, const ChoiceList& options) const {
        double visits = 0, sum = 0;
        for (Choice c : options) { visits += arms[c.code].visits; sum += arms[c.code].total; }
        const double average = visits > 0 ? sum / visits : 0.5, root = std::sqrt(visits + 1);
        Choice best = options.list[0];
        double bestScore = -1;
        for (Choice c : options) {
            const Arm& arm = arms[c.code];
            const double chance = std::max(guide[c.code], 0.01f);
            const double score = (arm.visits ? arm.total / arm.visits : average) + options_.guideWeight * chance * root / (1 + arm.visits);
            if (score > bestScore) { bestScore = score; best = c; }
        }
        return best;
    }

    const Simulator& sim_;
    std::vector<State> roots_;         // one for each version of their team
    std::vector<Side> disguises_;      // other versions of our team
    ChoiceList allowed_;
    std::vector<ChoiceList> expected_;
    double exploration_;
    double scale_;
    const Weights& weights_;
    std::vector<Weights> byAlive_;   // with this many Pokemon left; empty without late weights
    std::vector<GamePlan> plans_;    // made anew for every decision and every guess at their team
    std::vector<std::function<double(const State&)>> judges_;   // the same when something else judges, such as the network
    double careless_, temperature_, truthTries_, truthWeight_ = 1;
    Lean lean_;
    std::vector<double> bold_;                 // how often they predict us, for each version of their team
    struct Careless { ChoiceList options; std::array<double, 14> upTo{}; int left = 0; };   // upTo: running total of the chances
    std::vector<Careless> person_;             // for each version of their team
    std::vector<std::vector<double>> usual_;   // and how often people make each of their choices now
    const SearchOptions& options_;
    std::vector<std::array<float, Choice::kCodes>> guides_;
    std::vector<Node> nodes_;
    std::vector<int> table_ = std::vector<int>(1 << 15, -1);   // size must stay a power of two
    std::vector<Stats> stats_;
    std::vector<SharedArms> shared_;
    std::vector<std::array<Arms, Choice::kCodes>> both_;   // the first turn, for each version of theirs: [their choice][ours]
    std::vector<Step> path_;
    long iterations_ = 0, trueIterations_ = 0;
};

struct Tally {
    std::array<double, Choice::kCodes> share{}, value{};
    long iterations = 0;
    int worlds = 0;
    std::vector<WorldResult> theirs;
};

}  // namespace

SearchResult search(const Simulator& sim, const WorldSampler& sample, const SearchOptions& options) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    std::vector<Tally> tallies(options.threads);

    auto worker = [&](int id) {
        Rng rng(options.seed * 1000003 + id * 7919 + 1);
        Tally& tally = tallies[id];
        const int trees = options.scout > 0 ? std::max(1, options.scoutTrees) : options.worldsPerThread;
        for (int w = 0; w < trees; w++) {
            std::vector<State> worlds;
            for (int i = 0; i < std::clamp(options.scout, 1, kMaxVersions); i++) worlds.push_back(sample(rng));
            Tree tree(sim, worlds, options, rng);
            const auto deadline = start + std::chrono::microseconds(1000LL * options.milliseconds * (w + 1) / trees);
            // At least one round in each world, even when the computer was busy and the time is up.
            do for (int i = 0; i < 64; i++) tree.iterate(rng);
            while (options.iterations ? tree.iterations() < options.iterations : Clock::now() < deadline);
            // Pace adds up several searches by their number of worlds, so that stands for the time spent.
            const double counts = options.scout > 0 ? static_cast<double>(options.worldsPerThread) / trees : 1;
            const Arms ours = tree.ourArms();
            for (int c = 0; c < Choice::kCodes; c++) {
                const Arm& arm = ours[c];
                if (!arm.visits) continue;
                const double share = arm.visits / std::max(1L, tree.trueIterations());
                tally.share[c] += share * counts;
                tally.value[c] += share * counts * arm.total / arm.visits;
            }
            for (size_t i = 0; options.askTheirs && i < worlds.size(); i++) {
                WorldResult& theirs = tally.theirs.emplace_back(WorldResult{worlds[i], {}, {}, {}});
                auto list = [](const Arms& arms, std::vector<ActionResult>& out) {
                    double visits = 0;
                    for (const Arm& arm : arms) visits += arm.visits;
                    for (int c = 0; c < Choice::kCodes; c++)
                        if (arms[c].visits) out.push_back({Choice{static_cast<uint8_t>(c)}, arms[c].visits / visits, arms[c].total / arms[c].visits});
                };
                list(tree.theirArms(static_cast<int>(i)), theirs.actions);
                list(ours, theirs.ours);
                for (const ActionResult& b : theirs.actions) {
                    std::vector<double>& row = theirs.against.emplace_back();
                    for (const ActionResult& a : theirs.ours) row.push_back(tree.against(static_cast<int>(i), b.choice.code, a.choice.code));
                }
            }
            tally.iterations += tree.iterations();
        }
        tally.worlds = options.worldsPerThread;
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
    for (Tally& t : tallies) for (WorldResult& w : t.theirs) result.theirs.push_back(std::move(w));
    result.iterations = sum.iterations;
    result.worlds = sum.worlds;
    for (int c = 0; c < Choice::kCodes; c++)
        if (sum.share[c] > 0)
            result.actions.push_back({Choice{static_cast<uint8_t>(c)}, sum.share[c] / std::max(1, sum.worlds), sum.value[c] / sum.share[c]});
    std::sort(result.actions.begin(), result.actions.end(), [](const ActionResult& a, const ActionResult& b) { return a.share > b.share; });
    return result;
}
