// Checks that the pool of own teams keeps its promises. The battles are few and shallow, so the
// teams are not good; only the rules matter here.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

#include "mastery.h"
#include "meta.h"
#include "settings.h"
#include "team_pool.h"
#include "teams.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

int main(int argc, char** argv) {
    if (argc > 1) std::filesystem::current_path(argv[1]);
    const Dex dex("data/gen9");
    const Simulator sim(dex);
    const std::string root = (std::filesystem::temp_directory_path() / "oubot_test_pool").string();
    std::filesystem::remove_all(root);

    GrowOptions o;
    o.folder = root + "/pool";
    o.games = root + "/logs";
    o.rounds = 2;
    o.changes = 4;
    o.practiceGames = 2;
    o.examGames = 6;
    o.search.iterations = 16;
    CHECK(loadPool(o.folder).empty());
    growPool(sim, o);

    std::vector<PoolTeam> pool = loadPool(o.folder);
    CHECK(pool.size() >= 6 && pool.size() <= 8);
    std::map<std::string, int> teamsWith;
    for (const PoolTeam& t : pool) {
        const std::vector<std::string> six = speciesOf(dex, t.sets);
        CHECK(std::set<std::string>(six.begin(), six.end()).size() == 6);      // Species Clause
        CHECK(t.games >= o.examGames && t.wins >= 0 && t.wins <= t.games);
        for (const std::string& species : six) teamsWith[species]++;
        for (const Team& v : t.variants) CHECK(speciesOf(dex, v) == six && packTeam(dex, v) != packTeam(dex, t.sets));
        for (const PoolTeam& other : pool) {
            if (&other == &t) continue;
            const auto theirs = speciesOf(dex, other.sets);
            CHECK(std::count_if(six.begin(), six.end(), [&](const std::string& s) { return std::count(theirs.begin(), theirs.end(), s) > 0; }) <= 3);
        }
    }
    for (const auto& [species, count] : teamsWith) CHECK(count <= 4);

    // Inventing: legal teams that share at most three Pokemon with every published one.
    o.rounds = 1;
    o.onlyInvent = true;
    growPool(sim, o);
    const Meta meta(dex, "data/meta/gen9ou");
    int ideas = 0;
    if (std::filesystem::exists(o.folder + "/ideas"))
        for (const auto& file : std::filesystem::directory_iterator(o.folder + "/ideas")) {
            ideas++;
            const Team idea = loadTeam(file.path().string());
            const std::vector<std::string> six = speciesOf(dex, idea);
            CHECK(std::set<std::string>(six.begin(), six.end()).size() == 6);
            for (const FullSet& set : idea) CHECK(std::set<std::string>(set.moves.begin(), set.moves.end()).size() == 4);
            for (const auto* list : {&meta.sampleTeams(), &meta.tournamentTeams()})
                for (const SampleTeam& known : *list) {
                    const auto theirs = speciesOf(dex, known.pokemon);
                    CHECK(std::count_if(six.begin(), six.end(), [&](const std::string& s) { return std::count(theirs.begin(), theirs.end(), s) > 0; }) <= 3);
                }
        }
    CHECK(ideas == 8);
    o.onlyInvent = false;
    pool = loadPool(o.folder);

    // Real games. The strength moves by the surprise divided by the games plus 100.
    PoolTeam lucky;
    lucky.games = 1000;
    lucky.wins = 600;
    lucky.realGames = 4;
    lucky.realSurprise = 2;                                     // won all 4, expected 2
    CHECK(std::abs(lucky.strength() - 0.6 - 2.0 / 104) < 1e-9);   // so four wins are worth 2 points

    // A team that keeps losing real games leaves, however good it is in practice.
    std::filesystem::create_directories(o.games);
    std::ofstream log(o.games + "/games.jsonl");
    const std::string loser = pool[0].name;
    for (int i = 0; i < 400; i++)
        log << "{\"format\":\"gen9ou\",\"source\":\"ladder\",\"result\":0,\"rating_before\":1500,\"opponent_rating\":1500,\"team\":\"" << packTeam(dex, pool[0].sets) << "\"}\n";
    // Games against itself don't count.
    for (int i = 0; i < 400; i++)
        log << "{\"format\":\"gen9ou\",\"source\":\"arena\",\"result\":0,\"team\":\"" << packTeam(dex, pool[1].sets) << "\"}\n";
    log.close();
    o.rounds = 1;
    o.seed = 2;
    if (pool.size() > 6) {
        growPool(sim, o);
        for (const PoolTeam& t : loadPool(o.folder)) CHECK(t.name != loser);
        CHECK(std::filesystem::exists(o.folder + "/retired/" + loser + ".txt"));
    }

    // A folder with somebody's own teams must stay as it is.
    std::filesystem::create_directories(root + "/mine");
    std::ofstream(root + "/mine/my_team.txt") << "a team";
    o.folder = root + "/mine";
    bool refused = false;
    try { growPool(sim, o); } catch (const std::exception&) { refused = true; }
    CHECK(refused && std::filesystem::exists(root + "/mine/my_team.txt"));

    // The search for the strongest teams, as small as possible. What it finds must be new and fit together.
    GrowOptions s = o;
    s.folder = root + "/nothing";
    s.generations = 1;
    s.practiceGames = 1;
    s.examGames = 2;
    s.examSteps = 16;
    s.without = "zamazenta";
    const StrongTeams strong = findStrongest(sim, s, {{"known", pool[0].sets}});
    CHECK(strong.known.size() == 1 && strong.known[0].games == 2);
    CHECK(!strong.found.empty() && !strong.opponents.empty());
    for (const StrongTeam& t : strong.found) CHECK(t.sets.size() == 6 && t.games == 2 && packTeam(dex, t.sets) != packTeam(dex, pool[0].sets));
    for (const StrongTeam& t : strong.found) for (const FullSet& set : t.sets) CHECK(set.species.find("amazenta") == std::string::npos);

    std::filesystem::remove_all(root);
    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
