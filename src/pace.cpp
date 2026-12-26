#include "pace.h"

#include <algorithm>
#include <cmath>

SearchResult combine(SearchResult a, SearchResult b) {
    SearchResult out;
    out.iterations = a.iterations + b.iterations;
    out.worlds = a.worlds + b.worlds;
    if (!out.worlds) return out;
    out.actions = std::move(a.actions);
    for (ActionResult& x : out.actions) { x.value *= x.share * a.worlds; x.share *= a.worlds; }   // sums for now
    for (const ActionResult& y : b.actions) {
        auto it = std::find_if(out.actions.begin(), out.actions.end(), [&](const ActionResult& x) { return x.choice == y.choice; });
        if (it == out.actions.end()) it = out.actions.insert(it, {y.choice, 0, 0});
        it->share += y.share * b.worlds;
        it->value += y.value * y.share * b.worlds;
    }
    for (ActionResult& x : out.actions) { x.value = x.share > 0 ? x.value / x.share : 0.5; x.share /= out.worlds; }
    std::sort(out.actions.begin(), out.actions.end(), [](const ActionResult& x, const ActionResult& y) { return x.share > y.share; });
    out.theirs = std::move(a.theirs);
    for (WorldResult& w : b.theirs) out.theirs.push_back(std::move(w));
    return out;
}

// On the ladder we get 150 seconds and about 10 more per turn; in long battles less, and in the end
// nothing. Spending an eighth of what is above a small reserve is generous early on and still
// never uses it up, however long the battle is, even when several battles share this processor.
double longestThink(const BattleView::Timer& timer, int games) {
    constexpr double kReserve = 20;                    // seconds
    if (!timer.running) return 1e9;
    return 1000 * std::max(std::max(timer.total, 0.0) / 200, std::min((timer.total - kReserve) / 8, timer.turn / 6)) / games;
}

double Pace::limitFor(BattleView::Timer timer) {
    if (options_.clocks) {
        if (timer.running) options_.clocks->set(this, timer.total);
        else options_.clocks->forget(this);
        const double lowest = options_.clocks->lowest(1e9);
        if (lowest < 1e9) timer = {true, timer.running ? std::min(timer.turn, lowest) : lowest, lowest};
    }
    return longestThink(timer, options_.clocks ? options_.clocks->playing() : 1);
}

// Nothing to think about: one choice got most of the attention, or the battle is as good as over.
static bool obvious(const SearchResult& r) {
    if (r.actions.size() < 2) return true;
    const ActionResult& best = r.actions[0];
    return best.share > 0.75 || best.value > 0.98 || best.value < 0.02;
}
static bool closeCall(const SearchResult& r) { return r.actions.size() > 1 && r.actions[1].share > 0.6 * r.actions[0].share; }

SearchResult Pace::think(const Simulator& sim, const WorldSampler& sample, SearchOptions search, double stakes, bool fewLeft, double limit) {
    search.milliseconds = std::max(1, static_cast<int>(std::min<double>(search.milliseconds, limit)));
    const bool deep = options_.deepEndgame && fewLeft;
    if ((!options_.saveTime && !deep) || search.worldsPerThread < 2 || search.iterations) return ::search(sim, sample, search);

    // The time is spent in slices, one per guess at the hidden sets. Near the end little is
    // hidden, so half as many guesses get twice the time each.
    const int slices = std::max(2, deep ? search.worldsPerThread / 2 : search.worldsPerThread);
    const double slice = static_cast<double>(search.milliseconds) / slices;
    uint64_t seed = search.seed;
    auto run = [&](int count, double each) {
        SearchOptions o = search;
        o.worldsPerThread = count;
        o.milliseconds = std::max(1, static_cast<int>(std::lround(count * each)));
        o.seed = seed++;
        return ::search(sim, sample, o);
    };
    if (!options_.saveTime) return run(slices, slice);

    const int first = std::max(1, slices / 2);
    SearchResult result = run(first, slice);
    if (stakes <= 1 && obvious(result)) {
        bank_ += (slices - first) * slice;
        return result;
    }
    // At most half of the bank at once: another hard turn may follow.
    double extra = 0;
    if (closeCall(result) || stakes > 1 || deep) extra = std::min(bank_ / 2, search.milliseconds * std::max(1.0, stakes));
    extra = std::clamp(extra, 0.0, std::max(0.0, limit - search.milliseconds));
    bank_ -= extra;
    const double left = (slices - first) * slice + extra;
    // Near the end, longer looks. Otherwise more guesses, each as long as before.
    const int more = deep ? slices - first : std::max(slices - first, static_cast<int>(left / slice));
    return combine(std::move(result), run(more, left / more));
}
