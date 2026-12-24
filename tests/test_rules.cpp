// Compares rules.h with answers produced by Pokemon Showdown itself.
//   test_rules <rules_fixture.txt>
#include "rules.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>

using namespace rules;

// A few checks need no data at all, so the compiler can run them.
// Garchomp (base Speed 102) with 32 Speed points and a Jolly nature.
static_assert(kChampionsOU.stat(SPE, 102, 32, *find_nature("Jolly")) == 169);
static_assert(kGen9OU.stat(SPE, 102, 252, *find_nature("Jolly")) == 333);
static_assert(!find_nature("NotANature"));

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: test_rules <rules_fixture.txt>\n";
        return 2;
    }
    std::ifstream file(argv[1]);
    if (!file) {
        std::cerr << "cannot open " << argv[1] << "\n";
        return 2;
    }

    std::map<std::string, int> passed;
    int failed = 0;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream in(line);
        std::string kind, mod;
        in >> kind >> mod;
        const Rules& r = mod == "champions" ? kChampionsOU : kGen9OU;
        bool ok = false;

        if (kind == "stat") {
            std::string nature_name;
            StatArray base{}, training{}, want{};
            in >> nature_name;
            for (int& v : base) in >> v;
            for (int& v : training) in >> v;
            for (int& v : want) in >> v;
            const auto nature = find_nature(nature_name);
            ok = in && nature && r.stats(base, training, *nature) == want;
        } else if (kind == "pp") {
            int base = 0, boostable = 0, want = 0;
            in >> base >> boostable >> want;
            ok = in && r.max_pp(base, boostable != 0) == want;
        } else if (kind == "hp") {
            int hp = 0, max_hp = 0, want = 0;
            in >> hp >> max_hp >> want;
            ok = in && r.shown_percent(hp, max_hp) == want;
        } else if (kind == "status") {
            // The fixture counts battles by number of turns lost. Turn our
            // per-attempt chances into the same distribution and allow for
            // random noise: four standard errors.
            std::string status;
            double battles = 0;
            in >> status >> battles;
            ok = static_cast<bool>(in);
            double still_stuck = 1.0;
            for (int lost = 0; lost <= 4; ++lost) {
                double seen = 0;
                in >> seen;
                double recover = 1.0 - r.full_paralysis_chance;
                if (status == "slp") recover = r.wake_chance_on(lost + 1);
                if (status == "frz") recover = r.thaw_chance_on(lost + 1);
                const double p = lost == 4 ? still_stuck : still_stuck * recover;
                still_stuck -= p;
                const double noise = 4 * std::sqrt(p * (1 - p) / battles);
                if (!in || std::abs(seen / battles - p) > noise + 1e-9) ok = false;
            }
        }

        if (ok) {
            ++passed[mod + " " + kind];
        } else if (++failed <= 10) {
            std::cerr << "FAIL: " << line << "\n";
        }
    }

    for (const auto& [name, count] : passed) std::cout << name << ": " << count << " ok\n";
    std::cout << failed << " failed\n";
    return failed == 0 && !passed.empty() ? 0 : 1;
}
