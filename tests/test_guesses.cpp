// Checks that a guessed set never contradicts what we saw, even for unusual or unknown Pokemon.
#include <cstdio>
#include <filesystem>

#include "set_predictor.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

static int speedOf(const Dex& dex, const FullSet& set) { return buildMon(dex, set).stats[SPE] * (set.item == "choicescarf" ? 3 : 2) / 2; }

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const SetPredictor predictor(dex, false);   // only the written sets, so new statistics can't change the result
    Rng rng(7);

    // Great Tusk without a Choice Scarf can have any of these speeds, but common sets have only a few.
    Evidence tusk;
    tusk.species = "greattusk";
    tusk.item = "leftovers";
    for (int speed = 215; speed <= 295; speed += 10) {
        tusk.minSpeed = speed;
        tusk.maxSpeed = speed + 4;
        const FullSet set = predictor.sample(tusk, rng);
        const int got = speedOf(dex, set);
        int training = 0;
        for (int ev : set.evs) training += ev;
        check(got >= tusk.minSpeed && got <= tusk.maxSpeed, "a guess is as fast as what we saw");
        check(training <= 510, "a changed set stays within the training limit");
        check(set.item == "leftovers", "an item that we saw stays");
    }

    // Faster than it can be on its own: only a Choice Scarf explains that.
    tusk.item.clear();
    tusk.minSpeed = 400;
    tusk.maxSpeed = 100000;
    check(predictor.sample(tusk, rng).item == "choicescarf", "too fast means Choice Scarf");
    tusk.notChoice = true;
    check(predictor.sample(tusk, rng).item != "choicescarf", "no Choice Scarf after two different moves");

    // Nobody wrote a set for this one, and it isn't in the statistics.
    std::filesystem::current_path(root);   // the ladder statistics are looked up from here
    const SetPredictor withLadder(dex);
    Evidence unknown;
    unknown.species = "koraidon";
    const FullSet guess = withLadder.sample(unknown, rng);
    check(guess.moves.size() == 4, "an unknown Pokemon still gets four moves");
    check(!guess.ability.empty(), "an unknown Pokemon still gets its ability");

    if (!failures) std::puts("All guess tests passed.");
    return failures != 0;
}
