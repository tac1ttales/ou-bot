// Checks that the bot recognizes what a team is built around, that this changes with what the battle
// shows, and that the hints it gives reach the guessed sets.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "battle_view.h"
#include "frameworks.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

static std::vector<Evidence> teamOf(const std::vector<std::string>& species) {
    std::vector<Evidence> out;
    for (const std::string& id : species) { out.emplace_back(); out.back().species = id; }
    return out;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    std::filesystem::current_path(root);              // the statistics are found from here
    const Dex dex("data/gen9");
    const SetPredictor sets(dex);
    const std::string file = (std::filesystem::temp_directory_path() / "oubot_test_frameworks.txt").string();
    // Made-up habits, so that new data can't change the result. Lifts are logarithms times 100.
    std::ofstream(file) << "pokemon araquanid\n"
                           "mate glimmora|item redcard 0\n"
                           "move endure|item custapberry 200|item redcard -200\n"
                           "with stickyweb|item custapberry 100|item redcard -100\n"
                           "without stickyweb|item custapberry -300|item redcard 100\n";
    Frameworks frameworks(dex, sets, file);
    frameworks.own = frameworks.frameworks = 1;
    constexpr int kWeb = kPlaystyles + static_cast<int>(Plan::StickyWeb), kScreens = kPlaystyles + static_cast<int>(Plan::Screens);

    auto study = [&](std::vector<Evidence>& team) {
        std::vector<Evidence*> all;
        for (Evidence& e : team) all.push_back(&e);
        return frameworks.study(all);
    };
    auto custapShare = [&](const Evidence& seen) {
        Rng rng(3);
        int custap = 0;
        for (int i = 0; i < 2000; i++) custap += sets.sample(seen, rng).item == "custapberry";
        return custap / 2000.0;
    };

    // --- at team preview ---
    std::vector<Evidence> team = teamOf({"araquanid", "glimmora", "gholdengo", "greattusk", "ceruledge", "ironvaliant"});
    const double usual = custapShare(team[0]);
    const FrameworkChances preview = study(team);
    check(preview[kWeb] > 0.9, "Araquanid means Sticky Web");
    check(preview[kScreens] < 0.5, "and not screens");
    double styles = 0;
    for (int i = 0; i < kPlaystyles; i++) styles += preview[i];
    check(std::abs(styles - 1) < 0.01, "the playstyles add up to 1");
    const double onWebTeam = custapShare(team[0]);
    check(onWebTeam > usual + 0.1, "the framework changes the guessed items");
    check(!team[1].hints, "a Pokemon without known habits gets no hints");

    // --- as the battle goes on ---
    team[0].moves = {"endure"};
    study(team);
    const double withEndure = custapShare(team[0]);
    check(withEndure > onWebTeam + 0.02, "its own moves count too");
    team[0].moves = {"liquidation", "leechlife", "lunge", "rest"};
    const FrameworkChances noWeb = study(team);
    check(noWeb[kWeb] < 0.1, "four other moves: no Sticky Web after all");
    check(custapShare(team[0]) < usual - 0.1, "and then the guesses change back");
    team[0].moves = {"stickyweb"};
    check(study(team)[kWeb] == 1, "a move that was used is certain");
    team[0].item = "leftovers";
    study(team);
    check(custapShare(team[0]) == 0, "an item that we saw stays");

    // --- weather, and formes that change in battle ---
    std::vector<Evidence> rain = teamOf({"pelipper", "barraskewda", "kingdra", "archaludon", "greattusk", "ironvaliant"});
    check(study(rain)[static_cast<int>(Playstyle::Rain)] > 0.9, "Pelipper means rain");
    check(startingForme(dex, "palafinhero") == "palafin" && startingForme(dex, "ogerponwellspringtera") == "ogerponwellspring" && startingForme(dex, "gliscor") == "gliscor", "habits belong to the forme before the battle");

    // --- saved and read again ---
    const std::string copy = file + ".copy";
    frameworks.save(copy);
    Frameworks again(dex, sets, copy);
    again.own = again.frameworks = 1;
    std::vector<Evidence> first = teamOf({"araquanid", "glimmora", "gholdengo", "greattusk", "ceruledge", "ironvaliant"}), second = first;
    study(first);
    std::vector<Evidence*> all;
    for (Evidence& e : second) all.push_back(&e);
    again.study(all);
    check(first[0].hints->items == second[0].hints->items, "saving and reading changes nothing");

    std::filesystem::remove(file);
    std::filesystem::remove(copy);
    std::printf(failures ? "%d checks failed\n" : "frameworks: all checks passed\n", failures);
    return failures ? 1 : 0;
}
