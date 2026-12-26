// What is banned must not turn up in the bot's teams or in its guesses at the opponent's sets.
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "legal.h"
#include "meta.h"
#include "set_predictor.h"

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); failures++; } } while (0)

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc > 1) fs::current_path(argv[1]);
    const Dex dex("data/gen9");
    const std::string real = "data/meta/gen9ou";
    const std::string folder = (fs::temp_directory_path() / "oubot-test-legal").string();
    fs::remove_all(folder);
    CHECK(Legal(folder).pokemon("kyogre"));      // no list, so nothing is known to be banned

    // Pretend that the most used Pokemon and a common move were banned, and that only the list knows it yet.
    const std::string gone = Meta(dex, real).ranking()[0].id;
    fs::copy(real, folder, fs::copy_options::recursive);
    std::ofstream(folder + "/legal.json") << "{\"date\":\"2026-12-25\",\"banned\":{\"pokemon\":[\"" << gone << "\"],\"moves\":[\"uturn\"],\"items\":[],\"abilities\":[]}}\n";
    const Legal legal(folder);
    CHECK(!legal.pokemon(gone) && legal.pokemon("kyogre"));
    CHECK(!legal.move("uturn") && legal.move("voltswitch"));

    const Meta meta(dex, folder);
    CHECK(meta.candidates().size() > 300);
    for (const Candidate& c : meta.candidates()) CHECK(legal.set(c.set));
    CHECK(!meta.recentTeams().empty() && !meta.tournamentTeams().empty());
    for (const auto* teams : {&meta.sampleTeams(), &meta.recentTeams(), &meta.tournamentTeams()})
        for (const SampleTeam& team : *teams) for (const FullSet& set : team.pokemon) CHECK(legal.set(set));

    // The sets that the bot guesses for others follow the real list.
    const Legal today(real);
    const SetPredictor sets(dex, false);
    Rng rng(1);
    for (int i = 0; i < 200; i++) for (const FullSet& set : sets.randomTeam(rng)) CHECK(today.set(set));

    fs::remove_all(folder);
    std::puts(failures ? "FAILED" : "legal: all checks passed");
    return failures != 0;
}
