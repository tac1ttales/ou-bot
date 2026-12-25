// Checks choosing the master teams and keeping them up to date.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

#include "masters.h"
#include "teams.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    const Meta meta(dex, root + "/data/meta/gen9ou");
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "oubot_test_masters";
    std::filesystem::remove_all(folder);
    std::vector<std::vector<FullSet>> real;
    for (const SampleTeam& t : meta.sampleTeams()) if (t.pokemon.size() == 6) real.push_back(t.pokemon);

    {   // Luck doesn't make a team clearly better.
        auto scored = [](double won, int games) { MasterTeam m; m.score = {won, games}; return m; };
        CHECK(!clearlyBetter(scored(55, 100), scored(45, 100)));
        CHECK(clearlyBetter(scored(600, 1000), scored(500, 1000)));
        CHECK(!clearlyBetter(scored(500, 1000), scored(600, 1000)));
        // Real games count, but a few of them change almost nothing.
        MasterTeam unlucky = scored(600, 1000);
        unlucky.realGames = 5;
        unlucky.realSurprise = -2;
        CHECK(!clearlyBetter(scored(600, 1000), unlucky));
        unlucky.realGames = 200;
        unlucky.realSurprise = -40;
        CHECK(clearlyBetter(scored(600, 1000), unlucky));
    }
    const MasterField field = splitField(dex, "test", real);
    {   // No team is on both sides, and nothing gets lost.
        std::set<std::vector<std::string>> practice;
        for (const auto& t : field.practice) practice.insert(speciesOf(dex, t));
        for (const auto& t : field.exam) CHECK(!practice.count(speciesOf(dex, t)));
        CHECK(field.practice.size() + field.exam.size() == real.size() && !field.exam.empty() && !field.practice.empty());
        CHECK(splitField(dex, "test", real).name == field.name);
        CHECK(splitField(dex, "test", real, {real[0]}).name != field.name);        // other rivals make another exam
        std::vector<std::vector<FullSet>> fewer(real.begin() + 1, real.end());
        CHECK(splitField(dex, "test", fewer).name != field.name);
    }
    {   // Who gets which place. The master teams here are made of six different Pokemon each.
        auto team = [&](size_t first) {
            std::vector<FullSet> out;
            std::set<std::string> have;
            for (const auto& c : meta.ranking()) {
                if (first > 0) { first--; continue; }
                FullSet s;
                s.species = c.id;
                if (have.insert(speciesOf(dex, {s})[0]).second) out.push_back(s);
                if (out.size() == 6) break;
            }
            return out;
        };
        auto entry = [&](size_t first, double won) {
            MasterTeam m;
            m.team = team(first);
            m.score = {won, 1000};
            return m;
        };
        MasterOptions o;
        o.places = 3;
        std::vector<MasterTeam> teams = {entry(0, 700), entry(10, 600)};
        CHECK(MasterTeams::placeFor(dex, teams, entry(20, 580), o) == 2);           // a free place
        CHECK(MasterTeams::placeFor(dex, teams, entry(20, 550), o) == -1);          // too weak: the place stays free
        CHECK(MasterTeams::placeFor(dex, teams, entry(1, 690), o) == -1);           // like the first one, but not better
        CHECK(MasterTeams::placeFor(dex, teams, entry(1, 800), o) == 0);
        teams.push_back(entry(20, 650));
        CHECK(MasterTeams::placeFor(dex, teams, entry(30, 620), o) == -1);          // could be luck
        CHECK(MasterTeams::placeFor(dex, teams, entry(30, 690), o) == 1);           // the weakest has to go
        teams.push_back(entry(30, 640));
        o.places = 4;                                                               // no Pokemon on more than two of them
        teams[0] = entry(3, 700); teams[1] = entry(6, 500);                         // share three Pokemon
        CHECK(MasterTeams::placeFor(dex, teams, entry(8, 990), o) == 1);            // four in common with the second one
        MasterTeam both = entry(40, 990);
        both.team[0] = teams[0].team[5];                                            // on the first two already
        CHECK(MasterTeams::placeFor(dex, teams, both, o) == 1);
        teams[1] = entry(6, 980);
        CHECK(MasterTeams::placeFor(dex, teams, both, o) == 0);                     // not the weakest, but one of those two has to go
        teams = {entry(0, 700), entry(10, 600), entry(20, 650)};
        o.places = 3;
        teams[1] = entry(2, 600);
        CHECK(MasterTeams::placeFor(dex, teams, entry(1, 990), o) == -1);           // like two of them
    }
    {   // Every other battle is against a rival. This one can't attack, so it loses most of them.
        std::vector<FullSet> harmless = real[1];
        for (FullSet& s : harmless) { s.moves = {"splash"}; s.item.clear(); }
        MasterField easy = field;
        easy.rivals = {harmless};
        SearchOptions search;
        search.iterations = 64;
        PracticeOptions o;
        const ExamScore plain = takeExam(sim, real[0], nullptr, field, search, 100, 3, o), mixed = takeExam(sim, real[0], nullptr, easy, search, 100, 3, o);
        CHECK(mixed.games == 100 && mixed.won >= 45 && mixed.rate() > plain.rate());
    }
    {   // A small run from start to end.
        SearchOptions search;
        search.iterations = 64;
        search.scout = 2;
        MasterOptions o;
        o.places = 1;
        o.examGames = 100;
        o.examSteps = 64;
        o.practice.games = 60;
        o.practice.rounds = 1;
        o.practice.threads = 4;
        o.practice.study.turns = 0;
        o.practice.sets = &sets;
        std::string said;
        o.practice.say = [&](const std::string& text) { said += text + "\n"; };
        MasterTeams masters(dex, meta, folder.string());
        CHECK(masters.teams().empty());
        masters.update(sim, {{"first team", real[0]}}, field, search, o);
        CHECK(masters.teams().size() == 1 && masters.teams()[0].name == "first_team" && masters.teams()[0].score.games == 100);

        const MasterTeams again(dex, meta, folder.string());
        CHECK(again.teams().size() == 1 && packTeam(dex, again.teams()[0].team) == packTeam(dex, real[0]));
        CHECK(again.teams()[0].field == field.name && std::abs(again.teams()[0].score.rate() - masters.teams()[0].score.rate()) < 1e-6);
        CHECK((again.teams()[0].practice.games > 0) == std::filesystem::exists(folder / "practice/first_team.txt"));

        // Nothing changed, so there is nothing to do.
        said.clear();
        masters.update(sim, {{"first team", real[0]}}, field, search, o);
        CHECK(said.empty());
        // Splash does nothing, so this team fails, and doesn't get a second try on the same field.
        std::vector<FullSet> weak = real[1];
        for (FullSet& s : weak) { s.moves = {"splash"}; s.item.clear(); }
        masters.update(sim, {{"weak", weak}}, field, search, o);
        CHECK(masters.teams().size() == 1 && masters.teams()[0].name == "first_team" && !said.empty());
        said.clear();
        MasterTeams(dex, meta, folder.string()).update(sim, {{"weak", weak}}, field, search, o);
        CHECK(said.empty());
        // A team that doesn't fit together never gets to play.
        said.clear();
        o.misfit = [](const std::vector<FullSet>&) { return std::string("no rain"); };
        masters.update(sim, {{"odd", real[3]}}, field, search, o);
        CHECK(masters.teams().size() == 1 && said.find("no rain") != std::string::npos);
        o.misfit = nullptr;
        // People bring other teams, so the master practices and is tested again.
        MasterField other = field;
        other.name = "later";
        masters.update(sim, {}, other, search, o);
        CHECK(masters.teams()[0].field == "later" && !said.empty());
        // It loses 30 real games in a row, while the bot wins with another team. The failed team may try again.
        MasterOptions lost = o;
        lost.games = (folder / "logs").string();
        std::filesystem::create_directories(lost.games);
        {
            std::ofstream out(folder / "logs/games.jsonl");
            for (int i = 0; i < 60; i++)
                out << "{\"format\":\"gen9ou\",\"source\":\"ladder\",\"team\":\"" << packTeam(dex, i % 2 ? real[0] : weak) << "\",\"result\":" << (i % 2 ? 0 : 1) << "}\n";
        }
        said.clear();
        masters.update(sim, {{"weak", weak}}, other, search, lost);
        CHECK(masters.teams()[0].losing && masters.teams()[0].realGames == 30 && said.find("fewer than expected") != std::string::npos && said.find("weak:") != std::string::npos);
        CHECK(MasterTeams(dex, meta, folder.string()).teams()[0].losing);
        // Nothing new happened, so there is nothing new to say.
        said.clear();
        masters.update(sim, {{"weak", weak}}, other, search, lost);
        CHECK(said.empty());
        // Stopping changes nothing.
        o.practice.stopping = [] { return true; };
        masters.update(sim, {{"second", real[2]}}, field, search, o);
        CHECK(masters.teams().size() == 1 && masters.teams()[0].field == "later");
    }
    if (failures == 0) std::printf("masters: all checks passed\n");
    return failures ? 1 : 0;
}
