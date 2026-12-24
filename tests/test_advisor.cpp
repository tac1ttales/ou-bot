// Checks the advisor on battles recorded twice: as the server's own lines, and as the text
// that Showdown's page made of them. Both must lead to the same picture of the battle.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "advisor.h"

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what.c_str());
    failures++;
}
static std::string readFile(const std::string& path) {
    std::ifstream in(path);
    check(static_cast<bool>(in), "open " + path);
    std::stringstream all;
    all << in.rdbuf();
    return all.str();
}

static void compareBattle(const Dex& dex, const BattleText& sentences, const std::string& path) {
    LogReader reader(dex, sentences, readPastedTeam(dex, readFile(path + ".team.txt")));
    BattleView fromServer(dex), fromPage(dex);
    for (BattleView* view : {&fromServer, &fromPage}) view->setRequest(Json::parse("{\"side\":{\"id\":\"p1\"}}"));
    const auto serverLines = splitString(readFile(path + ".server.log"), '\n');
    size_t at = 0;
    int turns = 0;
    double error = 0;
    for (const std::string& line : splitString(readFile(path + ".page.txt"), '\n'))
        for (const std::string& said : reader.read(line)) {
            fromPage.handleLine(said);
            if (said.rfind("|turn|", 0) != 0) continue;
            while (at < serverLines.size()) {
                fromServer.handleLine(serverLines[at]);
                if (serverLines[at++] == said) break;
            }
            turns++;
            for (int side = 0; side < 2; side++) {
                const SideView &a = fromServer.side(side), &b = fromPage.side(side);
                const SeenMon &x = a.mons[static_cast<size_t>(a.active)], &y = b.mons[static_cast<size_t>(b.active)];
                const std::string where = path + " " + said + " side " + std::to_string(side) + ": ";
                check(x.name == y.name, where + "who is active");
                check(std::fabs(x.hp - y.hp) < 0.1, where + "HP");
                error += std::fabs(x.hp - y.hp);
                check(x.status == y.status, where + "status");
                check(x.seen.moves == y.seen.moves, where + "moves seen");
                check(x.terastallized == y.terastallized, where + "Terastallized");
                check(a.live.boosts == b.live.boosts, where + "stat changes");
                check(a.live.stealthRock == b.live.stealthRock && a.live.spikes == b.live.spikes && a.live.toxicSpikes == b.live.toxicSpikes, where + "hazards");
            }
        }
    check(turns > 20, path + ": all turns were read");
    check(error / (2 * turns) < 0.01, path + ": HP is close on average");
    check(reader.waiting() == LogReader::Waiting::Over, path + ": sees the end");
    check(reader.ownTeamFits(), path + ": recognizes our team");
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".", dir = root + "/tests/advisor/";
    const Dex dex(root + "/data/gen9");
    const BattleText sentences(root + "/data/battle_text.txt");
    compareBattle(dex, sentences, dir + "a");        // these have nicknames such as "Tusk (the best)"
    compareBattle(dex, sentences, dir + "b");

    // The advice itself, from a copy of the whole page and from pieces of it.
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    SearchOptions search;
    search.iterations = 128;
    const std::string page = readFile(dir + "whole-page.txt");
    Advisor advisor(sim, sets, sentences, readPastedTeam(dex, readFile(root + "/teams/balance.txt")), search);
    check(advisor.waiting() == LogReader::Waiting::Nothing, "nothing to decide before the first paste");
    check(advisor.paste(page).empty(), "reads a whole page without a warning");
    check(advisor.waiting() == LogReader::Waiting::Move && advisor.reader().turn() == 2, "it is turn 2");
    check(std::fabs(advisor.view().side(1).mons[static_cast<size_t>(advisor.view().side(1).active)].hp - 0.49) < 0.001, "takes HP from the screen");
    const Advice advice = advisor.advise();
    check(!advice.ideas.empty() && !advice.reasons.empty(), "gives a suggestion with reasons");
    advisor.paste(page);
    check(advisor.reader().turn() == 2 && advisor.view().side(1).mons.size() == 6, "the same page twice changes nothing");

    const std::string next = "Great Tusk used Headlong Rush!\n(The opposing Samurott lost 49% of its health!)\n\nThe opposing Samurott fainted!\n\nfriend sent out Dragonite!\n\nTurn 3";
    check(advisor.paste(next).empty(), "adds a turn");
    check(advisor.reader().turn() == 3 && advisor.reader().team(1).mons[static_cast<size_t>(advisor.reader().team(1).active)].species == "dragonite", "Dragonite came in");
    advisor.paste("Turn 2\n" + next);
    check(advisor.reader().turn() == 3 && advisor.view().side(0).live.boosts[DEF] == -2, "a repeated turn counts once");
    check(!advisor.paste("Turn 7").empty(), "notices missing turns");
    check(advisor.setHp(0, 150) != "" && advisor.setHp(0, 40).empty(), "HP can be corrected");

    // After our own Pokemon fainted there is only the choice who comes in.
    advisor.forget();
    advisor.paste(page + "\nThe opposing Samurott used Razor Shell!\n(Great Tusk lost 15.7% of its health!)\n\nGreat Tusk fainted!");
    check(advisor.waiting() == LogReader::Waiting::Replacement, "asks who comes in");
    for (const Advice::Idea& idea : advisor.advise().ideas) check(idea.label.rfind("switch to ", 0) == 0, "only switches: " + idea.label);

    bool refused = false;
    try { readPastedTeam(dex, "Hello there"); } catch (const std::exception&) { refused = true; }
    check(refused, "refuses text that is not a team");
    if (!failures) std::printf("advisor: all checks passed\n");
    return failures ? 1 : 0;
}
