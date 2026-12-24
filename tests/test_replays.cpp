// Checks how replays are read and what the model of human choices says. tests/replay.jsonl is a
// public ladder battle without its players' names.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "human_model.h"
#include "replay_reader.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    Rng rng(1);
    std::string line;
    std::getline(std::ifstream(root + "/tests/replay.jsonl"), line);
    const Replay replay = readReplay(dex, sets, line, rng, 2);

    check(replay.result == 0 && replay.ratings[0] == 1568 && replay.ratings[1] == 1599, "finds the winner and the ratings");
    check(replay.turns.size() == 29 && replay.turns[0].turn == 1, "one position for every turn");
    if (replay.turns.size() != 29) return 1;
    auto name = [&](const Mon& m) { return dex.species(m.species).id; };
    auto hasMove = [&](const Mon& m, const char* id) { return std::any_of(m.moves.begin(), m.moves.end(), [&](const MoveSlot& s) { return s.id >= 0 && dex.move(s.id).id == id; }); };

    // Turn 1: Dragapult leaves for Kingambit while Gholdengo uses Shadow Ball.
    const ReplayTurn& first = replay.turns[0];
    const Side &one = first.state.sides[0], &two = first.state.sides[1];
    check(name(one.mon()) == "dragapult" && name(two.mon()) == "gholdengo", "knows who is in battle");
    check(first.known[0] && first.chosen[0].isSwitch() && name(one.mons[first.chosen[0].slot()]) == "kingambit", "finds a switch");
    check(first.known[1] && first.chosen[1].isMove() && dex.move(two.mon().moves[first.chosen[1].slot()].id).id == "shadowball", "finds a move");
    check(hasMove(two.mon(), "trick") && hasMove(two.mon(), "makeitrain"), "moves shown later were there from the start");
    check(two.mon().item == Item::choicescarf, "the item given away with Trick was its own before");
    // Turn 5: they have swapped items.
    check(replay.turns[4].state.sides[1].mon().item == Item::assaultvest, "after Trick it holds the other item");
    check(first.eyes[0].size() == 2 && name(first.eyes[1][0].sides[0].mon()) == "gholdengo", "each player sees their own side as side 0");

    int impossible = 0;
    for (const ReplayTurn& t : replay.turns)
        for (int s = 0; s < 2; s++) {
            const ChoiceList legal = sim.legalChoices(t.state, s);
            impossible += t.known[s] && std::find(legal.begin(), legal.end(), t.chosen[s]) == legal.end();
        }
    check(impossible == 0, "every choice was possible");
    std::string broken = line;
    broken.replace(broken.find("|win|"), 5, "|xxx|");
    check(readReplay(dex, sets, broken, rng).turns.empty(), "a battle without a winner is left out");

    // Ogerpon can knock out Landorus at turn 10. A model that likes knockouts should expect that.
    HumanModel model;
    const State& s = replay.turns[9].state;
    const ChoiceList legal = sim.legalChoices(s, 0);
    auto chances = model.chances(sim, s, 0, legal, 1500);
    check(std::abs(chances[0] - 1.0 / legal.count) < 1e-9, "without weights every choice is as likely");
    model.weights[CF_knocksOut] = 3;
    model.weights[CF_tera] = -3;
    chances = model.chances(sim, s, 0, legal, 1500);
    double total = 0;
    for (double c : chances) total += c;
    const Choice likely = legal.list[std::max_element(chances.begin(), chances.end()) - chances.begin()];
    check(std::abs(total - 1) < 1e-9, "the chances add up to 1");
    check(likely == replay.turns[9].chosen[0], "expects the knockout that happened");
    const std::string file = (std::filesystem::temp_directory_path() / "oubot-test-human-model.txt").string();
    model.save(dex, file, "test");
    HumanModel again;
    again.load(dex, file);
    check(again.weights == model.weights, "a saved model can be read back");
    std::filesystem::remove(file);

    // A bad habit counts for more with a weak player than with a strong one.
    const std::vector<double> usual = {0.7, 0.3}, good = {0.4, 0.6};
    check(personChances(usual, good, usualTemperature(1100))[0] > personChances(usual, good, usualTemperature(1800))[0], "strong players follow habits less");
    check(personChances(usual, {0.5, 0.5}, 0.1)[0] > 0.6, "between equally good choices, habits decide");

    std::printf(failures ? "%d checks failed\n" : "replays: all checks passed\n", failures);
    return failures != 0;
}
