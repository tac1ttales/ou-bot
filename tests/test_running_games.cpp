// Checks that a battle can be found again after the program was stopped in the middle of it.
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "running_games.h"
#include "teams.h"

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what.c_str());
    failures++;
}

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");

    // A team that was packed and read again is the same team.
    for (const auto& entry : fs::directory_iterator(root + "/teams/smogon")) {
        if (entry.path().extension() != ".txt") continue;
        const auto team = loadTeam(entry.path().string()), again = unpackTeam(packTeam(dex, team));
        bool same = team.size() == again.size();
        for (size_t i = 0; same && i < team.size(); i++) {
            const FullSet &a = team[i], &b = again[i];
            same = dex.speciesIndex(a.species) == dex.speciesIndex(b.species) && a.item == b.item && a.ability == b.ability && a.moves == b.moves &&
                   a.nature == b.nature && a.evs == b.evs && a.ivs == b.ivs && a.tera == b.tera && a.level == b.level;
        }
        check(same, "packing and unpacking " + entry.path().filename().string());
    }

    const std::string dir = (fs::temp_directory_path() / "oubot_running_test").string();
    fs::remove_all(dir);
    const RunningGames ours(dir, "connie@localhost"), others(dir, "other@localhost");
    check(ours.left().empty(), "no games before the first one");
    ours.add({"battle-gen9ou-1", "some|team", false});
    ours.add({"battle-gen9ou-2-abcpw", "team|two", true});
    others.add({"battle-gen9ou-3", "team", false});
    check(ours.left().size() == 2 && others.left().size() == 1, "every account sees its own games");
    ours.remove("battle-gen9ou-1");
    const auto left = ours.left();
    check(left.size() == 1 && left[0].room == "battle-gen9ou-2-abcpw" && left[0].team == "team|two" && left[0].challenged, "a finished game is forgotten, the other is kept whole");
    std::ofstream(dir + "/running/broken.txt") << "connie@localhost\nbattle";
    check(ours.left().size() == 1, "a file that was cut off is skipped");
    fs::remove_all(dir);

    if (!failures) std::printf("running games: all checks passed\n");
    return failures ? 1 : 0;
}
