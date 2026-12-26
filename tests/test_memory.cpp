// Checks what the bot remembers about earlier opponents and similar teams.
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "opponent_memory.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

static Evidence mon(const std::string& species, std::vector<std::string> moves = {}, const std::string& item = "") {
    Evidence e;
    e.species = species;
    e.moves = std::move(moves);
    e.item = item;
    return e;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");

    // Reading how somebody played.
    const std::string log =
        "|switch|p1a: Chomp|Garchomp, F|100/100\n|switch|p2a: Tusk|Great Tusk|371/371\n"
        "|turn|1\n|move|p1a: Chomp|Stealth Rock|p2a: Tusk\n|move|p2a: Tusk|Rapid Spin|p1a: Chomp\n"
        "|turn|2\n|switch|p1a: Clef|Clefable|100/100\n|move|p2a: Tusk|Earthquake|p1a: Clef\n"
        "|turn|3\n|move|p2a: Tusk|Knock Off|p1a: Clef\n|faint|p1a: Clef\n|switch|p1a: Chomp|Garchomp, F|100/100\n"
        "|turn|4\n|cant|p1a: Chomp|par\n";
    const SeenPlay play = readPlay(log, 0);
    check(play.lead == "garchomp", "finds the lead");
    check(play.actions.size() == 2, "a forced switch or a lost turn is not a decision");
    check(play.actions[0].action == "stealthrock" && play.actions[0].ours == "greattusk", "finds a move and who it was used against");
    check(play.actions[1].action == "switch" && play.actions[1].theirs == "garchomp", "finds a switch");

    OpponentMemory memory(dex);
    const std::vector<std::string> six = {"garchomp", "clefable", "gholdengo", "kingambit", "dragapult", "ogerponwellspring"};
    memory.add("Some One", {"2026-01-01", "", {mon("garchomp", {"stealthrock", "earthquake"}, "leftovers"), mon("clefable", {"moonblast"}), mon("gholdengo"), mon("kingambit"), mon("dragapult"), mon("ogerponwellspringtera", {"ivycudgel"})}, play});
    memory.add("someone", {"2026-01-02", "", {mon("garchomp", {"dragontail"}, "rockyhelmet"), mon("clefable"), mon("gholdengo"), mon("kingambit"), mon("dragapult"), mon("ogerponwellspring")}, play});
    auto recall = memory.recall("Someone", six);
    check(recall.shared == 6 && recall.games == 2, "the same player under the same name");
    check(recall.sets["garchomp"].size() == 1 && recall.sets["garchomp"][0].seen.item == "rockyhelmet", "the newer game wins");
    check(recall.sets["garchomp"][0].seen.moves.size() == 3, "older games fill the gaps");
    check(recall.sets.count("ogerpon") == 1, "a changed forme is the same Pokemon");
    check(recall.leads["garchomp"] > 0.6 && recall.leads["garchomp"] < 0.7, "two of two leads leave room for a third option");
    check(recall.switches == 2 && recall.turns == 4, "counts how often they switch");

    // A stranger with that team, and one with a similar team.
    const double exact = memory.recall("Stranger", six).sets["garchomp"][0].keep.item;
    auto similar = memory.recall("Stranger", {"kyurem", "clefable", "gholdengo", "kingambit", "dragapult", "ogerponwellspring"});
    check(similar.shared == 5 && similar.games == 0 && similar.leads.empty(), "recognizes a similar team, but not the player");
    check(similar.sets["ogerpon"][0].keep.moves < memory.recall("Stranger", six).sets["ogerpon"][0].keep.moves && exact < recall.sets["garchomp"][0].keep.item, "trusts a similar team less than the same one, and a stranger less than the player");
    check(similar.rocksMoved > 0, "somebody has to replace the Stealth Rock user");
    check(memory.recall("Stranger", {"kyurem", "zapdos", "gholdengo", "kingambit", "pecharunt", "ironmoth"}).sets.empty(), "two shared Pokemon mean nothing");

    // In a new battle, Garchomp meets Great Tusk again, where this player once used Stealth Rock.
    BattleView view(dex);
    view.setRequest(Json::parse(R"({"side":{"id":"p2","pokemon":[]}})"));
    for (const char* line : {"|switch|p1a: Chomp|Garchomp, F|100/100", "|switch|p2a: Tusk|Great Tusk|371/371", "|turn|1"}) view.handleLine(line);
    view.setRecall(recall);
    State world;
    world.sides[0].active = world.sides[1].active = 0;
    world.sides[0].mons[0].species = static_cast<int16_t>(dex.speciesIndex("greattusk"));
    world.sides[1].mons[0].species = static_cast<int16_t>(dex.speciesIndex("garchomp"));
    ChoiceList legal;
    for (int slot = 0; slot < 2; slot++) {
        world.sides[1].mons[0].moves[slot].id = static_cast<int16_t>(dex.moveIndex(slot ? "earthquake" : "stealthrock"));
        legal.add(Choice::move(slot));
    }
    Rng rng(1);
    int limited = 0;
    for (int i = 0; i < 200; i++) limited += view.expected(world, legal, rng).count > 0;
    check(limited == 0, "earlier choices don't limit what the opponent may do now");
    view.oldHabits = true;
    for (int i = 0; i < 200; i++) limited += view.expected(world, legal, rng).count > 0;
    check(limited > 20, "unless --habits asks for it");

    if (!failures) std::printf("memory: all checks passed\n");
    return failures ? 1 : 0;
}
