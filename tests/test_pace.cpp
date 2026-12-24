// Checks how thinking time is saved, spent and limited.
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include "pace.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    Rng rng(5);

    {   // Two searches count by their number of worlds.
        SearchResult a, b;
        a.worlds = 1; a.actions = {{Choice::move(0), 0.8, 0.6}, {Choice::move(1), 0.2, 0.5}};
        b.worlds = 3; b.actions = {{Choice::move(1), 1.0, 0.7}};
        const SearchResult c = combine(a, b);
        CHECK(c.worlds == 4 && c.actions[0].choice == Choice::move(1));
        CHECK(std::abs(c.actions[0].share - 0.8) < 1e-9 && std::abs(c.actions[1].share - 0.2) < 1e-9);
        CHECK(std::abs(c.actions[0].value - (0.2 * 0.5 + 3 * 0.7) / 3.2) < 1e-9);
    }
    {   // The clock: free when off, careful when low. 400 turns on a ladder clock never use it up,
        // even with five battles that wait for each other.
        CHECK(longestThink({}) > 1e6);
        CHECK(longestThink({true, 150, 150}) > 15000 && longestThink({true, 150, 20}) <= 100.001);
        CHECK(longestThink({true, 150, 150}, 5) > 3000);           // five battles at once still get 3 seconds each
        double total = 150, lowest = 150;
        for (int turn = 1; turn <= 400; turn++) {
            const double used = 5 * std::min(20000.0, longestThink({true, total, total})) / 1000;
            total -= used;
            lowest = std::min(lowest, total);
            total = std::min(150.0, total + (turn <= 100 ? 10 : turn <= 200 ? 5 : 0));
        }
        CHECK(lowest > 0);
    }
    {   // Five battles take turns. One has far less time than the others, and must not run out while they think.
        const auto clocks = std::make_shared<SharedClock>();
        std::vector<std::unique_ptr<Pace>> games;
        for (int i = 0; i < 5; i++) games.push_back(std::make_unique<Pace>(PaceOptions{false, false, 5, clocks}));
        std::array<double, 5> left{45, 150, 150, 150, 150};
        double lowest = 150;
        for (int turn = 1; turn <= 300; turn++) {
            double round = 0;
            for (size_t i = 0; i < 5; i++) round += std::min(3000.0, games[i]->limitFor({true, left[i], left[i]})) / 1000;
            for (double& x : left) { x -= round; lowest = std::min(lowest, x); }
        }
        CHECK(lowest > 3);                                                 // 300 turns without any time back
        games.erase(games.begin());                                        // that battle is over
        CHECK(games[0]->limitFor({true, 150, 150}) > 0);
        SharedClock two;
        two.set(&left, 30);
        two.set(&lowest, 90);
        two.forget(&left);
        CHECK(two.lowest(1e9) == 90);
    }
    {   // Over a battle's worth of positions, thinking takes no longer than without pacing.
        SearchOptions o;
        o.threads = 1;
        o.milliseconds = 40;
        Pace pace({true, true, 1, nullptr});
        const int positions = 40;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < positions; i++) {
            State s;
            const auto a = sets.randomTeam(rng), b = sets.randomTeam(rng);
            for (int k = 0; k < 6; k++) { s.sides[0].mons[k] = buildMon(dex, a[k]); s.sides[1].mons[k] = buildMon(dex, b[k]); }
            sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
            o.seed = i + 1;
            const SearchResult r = pace.think(sim, [&](Rng&) { return s; }, o, 1, i % 4 == 0);
            CHECK(!r.actions.empty() && r.worlds >= 1);
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        CHECK(pace.bank() >= 0);
        CHECK(ms + pace.bank() < positions * 40 * 2);         // a lot of slack, for a busy computer
    }
    std::printf(failures ? "%d checks failed\n" : "all pace checks passed\n", failures);
    return failures != 0;
}
