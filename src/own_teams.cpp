#include "own_teams.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>

constexpr int kDrafts = 48;     // per style; half of them drop out after each round
constexpr int kPractice = 20;   // practice battles per draft in the first round
constexpr int kTrial = 400;     // battles per team when a wacky team challenges the strong ones
constexpr double kProof = 2;    // how sure we must be that it is better, in standard errors

static double winRate(const BuiltTeam& team) { return team.practiceGames ? team.practiceWins / team.practiceGames : 0; }

// Strong teams are the ones to rely on. A wacky team only joins them when it is exceptional:
// clearly better than every one of them against the teams people really play. The builder kept
// each team because it won its practice battles, partly by luck, so all of them start again from
// zero here. True: the wacky team passed, and `strong` holds the new results, best first.
static bool isExceptional(const TeamBuilder& builder, std::vector<BuiltTeam>& strong, BuiltTeam& wacky, uint64_t seed) {
    std::vector<BuiltTeam> everyone = strong;
    everyone.push_back(wacky);
    for (BuiltTeam& team : everyone) { team.practiceGames = 0; team.practiceWins = 0; team.against = {}; }
    builder.practice(everyone, kTrial, seed);   // also sorts them, best first
    const auto same = [&](const BuiltTeam& team) { return team.members == wacky.members; };
    const auto found = std::find_if(everyone.begin(), everyone.end(), same);
    wacky = *found;
    everyone.erase(found);
    strong = everyone;
    const double ours = winRate(wacky), best = winRate(strong[0]);
    // How much the difference between two win rates moves by luck alone.
    const double luck = std::sqrt((ours * (1 - ours) + best * (1 - best)) / kTrial);
    return ours - best > kProof * luck;
}

std::vector<OwnTeam> buildOwnTeams(const Simulator& sim, const std::string& style, int count, uint64_t seed, const std::string& dir) {
    if (style != "best" && style != "strong" && style != "wacky" && style != "mix") throw std::runtime_error("--style must be best, strong, wacky or mix");
    const Dex& dex = sim.dex();
    const Meta meta(dex, "data/meta/" + std::string(dex.rules().format));
    std::printf("Building teams for what people played in %s (style: %s, seed %llu). This takes a minute or two; the bot logs in afterwards.\n", meta.month().c_str(), style.c_str(), static_cast<unsigned long long>(seed));
    std::fflush(stdout);
    const TeamBuilder builder(sim, meta, static_cast<int>(std::thread::hardware_concurrency()));

    std::filesystem::create_directories(dir);
    std::vector<OwnTeam> out;
    auto build = [&](Style which, int wanted) {
        return wanted > 0 ? builder.buildBest(which, wanted, std::max(kDrafts, 2 * wanted), kPractice, seed) : std::vector<BuiltTeam>();
    };
    auto keep = [&](const BuiltTeam& team, const char* label) {
        OwnTeam own;
        own.name = std::string(label) + "_" + meta.candidates()[team.members[0]].set.species;
        own.sets = builder.sets(team);
        std::ofstream(dir + "/" + own.name + ".txt") << exportTeam(dex, meta, own.sets);
        std::printf("  %s:", own.name.c_str());
        for (size_t i = 0; i < team.members.size(); i++)
            std::printf("%s %s", i ? "," : "", dex.species(dex.speciesIndex(own.sets[i].species)).name.c_str());
        const std::string record = builder.record(team);
        std::printf("\n      %s, won %.0f of %d practice battles%s%s\n", playstyleName(builder.playstyle(team)), team.practiceWins, team.practiceGames, record.empty() ? "" : ", ", record.c_str());
        out.push_back(own);
    };

    const int wackyCount = style == "wacky" ? count : style == "mix" ? count / 2 : style == "best" ? 1 : 0;
    std::vector<BuiltTeam> strong = build(Style::Strong, style == "best" ? count : count - wackyCount);
    std::vector<BuiltTeam> wacky = build(Style::Wacky, wackyCount);
    if (style == "best" && !strong.empty() && !wacky.empty()) {
        const bool passed = isExceptional(builder, strong, wacky[0], seed * 100 + 99);
        std::printf("Best wacky team: won %.0f%%, best strong team: %.0f%%. %s\n", 100 * winRate(wacky[0]), 100 * winRate(strong[0]),
                    passed ? "That is exceptional, so it joins." : "Not clearly better, so only strong teams play.");
        if (!passed) wacky.clear();
        else if (strong.size() > 1) strong.pop_back();   // it takes the place of the weakest
    }
    for (const BuiltTeam& team : strong) keep(team, "strong");
    for (const BuiltTeam& team : wacky) keep(team, "wacky");
    if (out.empty()) throw std::runtime_error("could not build a team");
    std::printf("Saved in %s\n", dir.c_str());
    std::fflush(stdout);
    return out;
}
