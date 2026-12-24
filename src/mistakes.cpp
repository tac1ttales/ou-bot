#include "mistakes.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>

#include "human_model.h"
#include "replay_reader.h"
#include "search.h"

namespace {

constexpr int kWorlds = 4, kSteps = 8192;       // guesses at the other team, and search steps in each
constexpr double kMistake = 0.10;               // giving up this much win chance is a mistake,
constexpr double kBlunder = 0.20;               // and this much a blunder

enum Mistake { NoEffect, MissedKnockout, StayedToFaint, SwitchedIntoHit, WastedMove, SlowMoveInDanger, Terastallized, NeedlessSwitch, WeakAttack, OtherMistake, kMistakes };
const char* const kMistakeNames[kMistakes] = {"attacked something immune", "missed a sure knockout", "stayed in and could be knocked out", "switched into a strong hit",
                                        "used a move that did nothing", "set up or healed while in danger", "wasted Terastallization", "switched without need",
                                        "picked the wrong attack", "something else"};

Mistake mistakeOf(const std::vector<ChoiceVector>& all, size_t picked, const ChoiceList& choices) {
    const ChoiceVector& f = all[picked];
    bool couldKnockOut = false;
    double danger = 0;
    for (const ChoiceVector& x : all) { couldKnockOut |= x[CF_knocksOutFirst] > 0; danger = std::max<double>(danger, x[CF_leavesDanger]); }
    if (f[CF_noEffect] > 0) return NoEffect;
    if (couldKnockOut && !f[CF_knocksOut]) return MissedKnockout;
    if (f[CF_switches] > 0) return f[CF_takesDamage] >= 0.5 ? SwitchedIntoHit : NeedlessSwitch;
    if (choices.list[picked].gimmick()) return Terastallized;
    if (f[CF_statusWasted] + f[CF_hazardAlreadyUp] + f[CF_nothingToClear] + f[CF_protectsAgain] > 0) return WastedMove;
    if (f[CF_status] > 0 && danger >= 0.6) return SlowMoveInDanger;
    if (danger >= 1 && !f[CF_knocksOutFirst]) return StayedToFaint;
    if (f[CF_status] == 0) return WeakAttack;
    return OtherMistake;
}

struct Row {
    int choices = 0, mistakes = 0, blunders = 0;
    double cost = 0, costSquared = 0;
    std::array<int, kMistakes> kinds{};
};

struct Finding { int rating; bool won; double cost, noise; Mistake kind; std::string values; };

SearchResult think(const Simulator& sim, const std::vector<State>& worlds, const Weights& weights, uint64_t seed) {
    SearchOptions o;
    o.threads = 1;
    o.worldsPerThread = static_cast<int>(worlds.size());
    o.iterations = kSteps;
    o.weights = weights;
    o.seed = seed;
    size_t next = 0;
    return search(sim, [&](Rng&) { return worlds[next++ % worlds.size()]; }, o);
}

double valueOf(const SearchResult& result, Choice c) {
    for (const ActionResult& a : result.actions) if (a.choice == c) return a.value;
    return -1;
}

}  // namespace

int measureMistakes(const Simulator& sim, const SetPredictor& sets, const MistakeOptions& options) {
    auto lines = loadReplayLines(options.folder);
    if (lines.empty()) throw std::runtime_error("no replays in " + options.folder + "; run scripts/update_replays.js first");
    Rng shuffle(options.seed);
    for (size_t i = lines.size(); i > 1; i--) std::swap(lines[i - 1], lines[static_cast<size_t>(shuffle.below(static_cast<int>(i)))]);

    constexpr int kPerPlayer = 5;                // a few choices from many battles, not many from a few
    std::vector<Finding> findings;
    std::mutex mutex;
    std::atomic<size_t> next{0};
    std::atomic<int> looked{0};
    auto worker = [&] {
        for (size_t i; looked < options.choices && (i = next++) < lines.size();) {
            Rng rng(options.seed * 1000003 + i);
            const Replay replay = readReplay(sim.dex(), sets, lines[i], rng, kWorlds);
            if (replay.turns.empty()) continue;
            for (int side = 0; side < 2; side++) {
                const int rating = replay.ratings[side] ? replay.ratings[side] : replay.id.rfind("smogtours-", 0) == 0 ? 1900 : 0;
                if (!rating) continue;
                for (int k = 0; k < kPerPlayer; k++) {
                    const ReplayTurn& t = replay.turns[static_cast<size_t>(rng.below(static_cast<int>(replay.turns.size())))];
                    if (!t.known[side]) continue;
                    const State& first = t.eyes[side][0];
                    const ChoiceList choices = sim.legalChoices(first, 0);
                    const Choice* at = std::find(choices.begin(), choices.end(), t.chosen[side]);
                    if (at == choices.end() || choices.count < 2) continue;
                    const SearchResult result = think(sim, t.eyes[side], options.weights, rng.next());
                    const double value = valueOf(result, *at);
                    if (value < 0) continue;
                    double best = 0;
                    for (const ActionResult& a : result.actions) if (a.share >= 0.05) best = std::max(best, a.value);
                    // Our own favourite, found by thinking again, also seems to cost something.
                    // That is how unsure these numbers are.
                    const double again = valueOf(result, think(sim, t.eyes[side], options.weights, rng.next()).actions.at(0).choice);
                    const Mistake kind = mistakeOf(describeChoices(sim, first, 0, choices), static_cast<size_t>(at - choices.begin()), choices);
                    looked++;
                    // "0.5120* 0.4980s": the value of every option. * marks the choice, s a switch, t Terastallizing.
                    std::string values;
                    for (const ActionResult& a : result.actions) {
                        char text[32];
                        std::snprintf(text, sizeof text, "%s%.4f%s%s", values.empty() ? "" : " ", a.value, a.choice.isSwitch() ? "s" : a.choice.gimmick() ? "t" : "", a.choice == *at ? "*" : "");
                        values += text;
                    }
                    std::lock_guard<std::mutex> lock(mutex);
                    findings.push_back({rating, (replay.result == 1) == (side == 0), std::max(0.0, best - value), again < 0 ? 0 : std::max(0.0, best - again), kind, values});
                }
            }
        }
    };
    std::vector<std::thread> threads;
    for (int i = 1; i < options.threads; i++) threads.emplace_back(worker);
    worker();
    for (std::thread& t : threads) t.join();

    if (!options.details.empty()) {
        std::ofstream out(options.details);
        out << "rating,won,cost,kind,values\n";
        for (const Finding& f : findings) out << f.rating << ',' << f.won << ',' << f.cost << ',' << kMistakeNames[f.kind] << ',' << f.values << '\n';
        if (!out) throw std::runtime_error("cannot write " + options.details);
    }

    std::map<int, Row> rows;                     // by the lowest rating of the group
    double noise = 0, costWon = 0, costLost = 0;
    int won = 0;
    for (const Finding& f : findings) {
        Row& row = rows[std::clamp(f.rating / 100 * 100, 1000, 1900)];
        row.choices++;
        row.cost += f.cost;
        row.costSquared += f.cost * f.cost;
        if (f.cost >= kMistake) { row.mistakes++; row.kinds[f.kind]++; }
        row.blunders += f.cost >= kBlunder;
        noise += f.noise;
        (f.won ? costWon : costLost) += f.cost;
        won += f.won;
    }
    const double n = static_cast<double>(findings.size());
    std::printf("%zu choices. Average cost %.1f%% win chance for the later winner, %.1f%% for the loser. Our own second opinion costs %.1f%%.\n", findings.size(),
                100 * costWon / std::max(1, won), 100 * costLost / std::max(1.0, n - won), 100 * noise / std::max(1.0, n));
    std::filesystem::create_directories(options.out);
    std::ofstream csv(options.out + "/mistakes.csv");
    csv << "rating_from,choices,average_cost,cost_spread,mistakes_per_100,blunders_per_100";
    for (const char* name : kMistakeNames) csv << ',' << name;
    csv << '\n';
    std::printf("rating  choices  avg cost  mistakes/100  blunders/100\n");
    for (const auto& [rating, r] : rows) {
        const double cost = r.cost / r.choices, spread = std::sqrt(std::max(0.0, r.costSquared / r.choices - cost * cost));
        std::printf("%4d+   %7d  %7.2f%%  %12.1f  %12.1f\n", rating, r.choices, 100 * cost, 100.0 * r.mistakes / r.choices, 100.0 * r.blunders / r.choices);
        csv << rating << ',' << r.choices << ',' << cost << ',' << spread << ',' << 100.0 * r.mistakes / r.choices << ',' << 100.0 * r.blunders / r.choices;
        for (int count : r.kinds) csv << ',' << 100.0 * count / r.choices;
        csv << '\n';
    }
    if (!csv) throw std::runtime_error("cannot write to " + options.out);
    std::printf("\nmistakes per 100 choices, by kind:\n%-36s", "");
    for (const auto& [rating, r] : rows) std::printf("%6d", rating);
    for (int k = 0; k < kMistakes; k++) {
        std::printf("\n%-36s", kMistakeNames[k]);
        for (const auto& [rating, r] : rows) std::printf("%6.1f", 100.0 * r.kinds[k] / r.choices);
    }
    std::printf("\nsaved %s/mistakes.csv\n", options.out.c_str());
    return 0;
}
