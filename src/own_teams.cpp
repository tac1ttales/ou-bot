#include "own_teams.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>

constexpr int kDrafts = 16;     // per style; half of them drop out after each round
constexpr int kPractice = 20;   // practice battles per draft in the first round

std::vector<OwnTeam> buildOwnTeams(const Simulator& sim, const std::string& style, int count, uint64_t seed, const std::string& dir) {
    if (style != "strong" && style != "wacky" && style != "mix") throw std::runtime_error("--style must be strong, wacky or mix");
    const Dex& dex = sim.dex();
    const Meta meta(dex, "data/meta/" + std::string(dex.rules().format));
    std::printf("Building teams for what people played in %s (style: %s, seed %llu). This takes a minute or two; the bot logs in afterwards.\n", meta.month().c_str(), style.c_str(), static_cast<unsigned long long>(seed));
    std::fflush(stdout);
    const TeamBuilder builder(sim, meta, static_cast<int>(std::thread::hardware_concurrency()));

    std::filesystem::create_directories(dir);
    std::vector<OwnTeam> out;
    auto add = [&](Style which, const char* label, int wanted) {
        if (wanted <= 0) return;
        for (const BuiltTeam& team : builder.buildBest(which, wanted, std::max(kDrafts, 2 * wanted), kPractice, seed)) {
            OwnTeam own;
            own.name = std::string(label) + "_" + meta.candidates()[team.members[0]].set.species;
            own.sets = builder.sets(team);
            std::ofstream(dir + "/" + own.name + ".txt") << exportTeam(dex, meta, own.sets);
            std::printf("  %s:", own.name.c_str());
            for (size_t i = 0; i < team.members.size(); i++)
                std::printf("%s %s", i ? "," : "", dex.species(dex.speciesIndex(own.sets[i].species)).name.c_str());
            std::printf(" (won %.0f of %d practice battles)\n", team.practiceWins, team.practiceGames);
            out.push_back(own);
        }
    };
    const int wacky = style == "wacky" ? count : style == "mix" ? count / 2 : 0;
    add(Style::Strong, "strong", count - wacky);
    add(Style::Wacky, "wacky", wacky);
    if (out.empty()) throw std::runtime_error("could not build a team");
    std::printf("Saved in %s\n", dir.c_str());
    std::fflush(stdout);
    return out;
}
