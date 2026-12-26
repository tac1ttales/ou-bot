// Putting the evidence about our teams together.
#include <cmath>
#include <cstdio>

#include "judge.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); failures++; } } while (0)

int main() {
    CHECK(judgeTeams({}).empty());

    // Nothing known: all the same, and much doubt.
    auto j = judgeTeams({{}, {}});
    CHECK(j[0].better == 0 && j[1].better == 0 && j[0].doubt > 0.04);

    // The exam counts, but less than it says.
    j = judgeTeams({{0.7, 0, 0}, {0.6, 0, 0}});
    CHECK(j[0].better > 0.01 && j[0].better < 0.05 && std::abs(j[0].better + j[1].better) < 1e-9);

    // Many real games beat a bad exam, a few don't.
    j = judgeTeams({{0.55, 80, 12}, {0.70, 80, 2}});
    CHECK(j[0].better > j[1].better);
    j = judgeTeams({{0.55, 3, 1}, {0.70, 3, 0}});
    CHECK(j[0].better < j[1].better);

    // Real games take away doubt.
    j = judgeTeams({{0.6, 200, 0}, {0.6, 0, 0}});
    CHECK(j[0].doubt < j[1].doubt);

    // A rating that is still climbing makes every team look good. That is no reason to prefer the one with more games.
    j = judgeTeams({{0.6, 100, 10}, {0.6, 50, 5}});
    CHECK(std::abs(j[0].better) < 1e-9 && std::abs(j[1].better) < 1e-9);

    std::puts(failures ? "FAILED" : "judge: all checks passed");
    return failures != 0;
}
