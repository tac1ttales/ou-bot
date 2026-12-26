// Checks what we conclude from rated games, with invented games whose truth we know.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>

#include "ladder_stats.h"

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what.c_str());
    failures++;
}

// n games with each of three teams; the last one wins `worse` less often than the others.
static std::vector<LadderGame> season(int n, double worse, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> unit(0, 1);
    std::vector<LadderGame> games;
    for (int i = 0; i < 3 * n; i++) {
        LadderGame g;
        g.team = i % 3 == 0 ? "A|x]B|x" : i % 3 == 1 ? "C|x]D|x" : "E|x]F|x";
        g.opponent = "opponent" + std::to_string(rng() % 40);
        g.expected = 0.4 + 0.3 * unit(rng);
        g.result = unit(rng) < g.expected - (i % 3 == 2 ? worse : 0) ? 1 : 0;
        games.push_back(g);
    }
    return games;
}

int main() {
    // An opponent who plays half of the games counts for 15% at most.
    std::vector<LadderGame> games;
    for (int i = 0; i < 100; i++) {
        LadderGame g;
        g.opponent = i < 50 ? "busy" : "other" + std::to_string(i);
        games.push_back(g);
    }
    const auto weights = opponentWeights(games);
    double busy = 0, total = 0;
    for (size_t i = 0; i < games.size(); i++) { total += weights[i]; if (i < 50) busy += weights[i]; }
    check(std::abs(busy / total - 0.15) < 0.001, "a busy opponent counts for 15%");
    check(weights[99] == 1, "a rare opponent counts in full");
    games.resize(50);
    check(std::abs(opponentWeights(games)[0] - 1) < 1e-9, "a single opponent keeps its weight");
    check(opponentWeights({}).empty(), "no games, no weights");

    // Equal teams are rarely called losing, a much worse one nearly always.
    int wrong = 0, found = 0, blamed = 0;
    for (unsigned seed = 0; seed < 300; seed++) {
        for (const TeamRecord& t : judgeTeams(season(200, 0, seed))) wrong += t.losing;
        for (const TeamRecord& t : judgeTeams(season(200, 0.25, seed + 1000))) (t.team[0] == 'E' ? found : blamed) += t.losing;
    }
    std::printf("equal teams called losing: %d of 900. A team that wins 25 points less: found %d of 300, others blamed %d\n", wrong, found, blamed);
    check(wrong <= 12, "luck is not called a problem");
    check(found >= 280 && blamed == 0, "a clearly worse team is found");
    for (const TeamRecord& t : judgeTeams(season(39, 0.6, 1))) check(!t.losing, "too few games to say anything");

    // Reading games: rated ones only, each once, and who came in from the log.
    const auto dir = std::filesystem::temp_directory_path() / "oubot_ladder_stats_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "copy");
    const std::string start = R"({"battle":"battle-gen9ou-1","date":"2026-12-25T01:00:00Z","format":"gen9ou","source":")";
    const std::string end = R"(","side":"p2","result":0,"rating_before":1500,"rating_after":1490,"opponent":"x","opponent_rating":1500,"team":"Samurott-Hisui||leftovers]Zapdos||boots",)"
                            R"("decisions":[{"turn":1,"chosen":"Scald","ideas":[["Rest",0.2,0.5],["Scald",0.8,0.6]]},{"turn":2,"chosen":"Rest","ideas":[["Rest",1,0.4]]}]})";
    for (const auto& place : {dir, dir / "copy"}) {
        std::ofstream(place / "games.jsonl") << start << "public ladder" << end << "\n" << start << "arena" << end << "\n" << start << "public ladder";
        std::ofstream(place / "battle-gen9ou-1.log") << "|switch|p1a: Zapdos|Zapdos|100/100\n|switch|p2a: Samurott|Samurott-Hisui, M|322/322\n|turn|1\n|turn|2\n";
    }
    const auto read = loadLadderGames(dir.string(), "gen9ou");
    check(read.size() == 1, "one rated game, found once");
    if (read.size() == 1) {
        check(read[0].expected == 0.5 && read[0].result == 0, "result and prediction");
        check(read[0].cameIn[0] && !read[0].cameIn[1], "only our own Pokemon came in");
        check(read[0].choices.size() == 2 && read[0].choices[0].pokemon == "Samurott-Hisui" && std::abs(read[0].choices[0].before - 0.6) < 1e-9 && std::abs(read[0].choices[0].after - 0.4) < 1e-9, "win chance before and after a choice");
        const auto doubts = possibleMistakes(read, 1);
        check(doubts.size() == 2 && doubts[0].fellInLosses == 1, "both choices were followed by a fall");
    }
    check(loadLadderGames(dir.string(), "gen9ou", "2026-12-26").empty(), "older games are left out");
    check(loadLadderGames((dir / "nowhere").string(), "gen9ou").empty(), "a missing folder is no error");
    std::filesystem::remove_all(dir);
    std::printf(failures ? "%d checks failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
