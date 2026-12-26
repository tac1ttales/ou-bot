#include "luck.h"

#include <algorithm>
#include <numeric>
#include <vector>

#include "game_plan.h"

Dice rollTheDice(const Simulator& sim, const SearchOptions& options, const SearchResult& result, Choice choice) {
    constexpr int kRolls = 60, kWorst = kRolls / 10;
    constexpr double kLikely = 0.15;   // replies that they choose less often are left out
    constexpr int kWorlds = 6;
    Dice out{0, 0};
    double weights = 0;
    int number = 0;
    for (const WorldResult& theirs : result.theirs) {
        if (number == kWorlds) break;
        const GamePlan plan(sim.dex(), theirs.world, options.planPriority);
        const auto judge = options.judgeFor ? options.judgeFor(theirs.world, options.team) : std::function<double(const State&)>();
        for (const ActionResult& reply : theirs.actions) {
            if (reply.share < kLikely) continue;
            Rng rng(static_cast<uint64_t>(number) * 7919 + reply.choice.code);   // the same dice for every choice
            std::vector<double> chances;
            for (int i = 0; i < kRolls; i++) {
                State s = theirs.world;
                sim.step(s, choice, reply.choice, rng);
                if (s.over()) { chances.push_back(s.result()); continue; }
                if (judge) { chances.push_back(judge(s)); continue; }
                const bool late = options.lateWeights && lateShare(s.sides[0].aliveCount() + s.sides[1].aliveCount()) >= 0.5;
                chances.push_back(evaluate(sim.dex(), s, late ? *options.lateWeights : options.weights, options.evalScale, &plan));
            }
            std::nth_element(chances.begin(), chances.begin() + kWorst, chances.end());
            out.unlucky += reply.share * std::accumulate(chances.begin(), chances.begin() + kWorst, 0.0) / kWorst;
            out.usual += reply.share * std::accumulate(chances.begin(), chances.end(), 0.0) / kRolls;
            weights += reply.share;
        }
        number++;
    }
    return weights > 0 ? Dice{out.usual / weights, out.unlucky / weights} : Dice{};
}

double LuckGuard::nudge(const BattleView&, const SearchResult& result, const ActionResult& action) {
    const Choice best = result.actions.front().choice;
    if (action.choice == best || result.theirs.empty() || result.theirs.front().world.sides[0].active < 0) return 0;
    const Dice risky = rollTheDice(sim_, options_, result, best), safe = rollTheDice(sim_, options_, result, action.choice);
    // Playing safe all the time loses battles, so this is only for clear cases.
    constexpr double kMuchBetter = 0.10, kCost = 0.005;
    return safe.unlucky - risky.unlucky >= kMuchBetter && safe.usual >= risky.usual ? kCost : 0;
}
